#include "HabitDetailActivity.h"

#include <GfxRenderer.h>
#include <I18n.h>
#include <Logging.h>
#include <esp_random.h>

#include <algorithm>
#include <cstdio>
#include <cstring>

#include "MappedInputManager.h"
#include "calendar/MonthCalendar.h"
#include "components/FlyleafStyle.h"
#include "components/MonthNavRow.h"
#include "components/UITheme.h"
#include "fontIds.h"
#include "habits/HabitCalendarView.h"
#include "habits/HabitClock.h"
#include "habits/HabitStreak.h"
#include "records/SdRecordIo.h"

using monthnav::drawCentered;
using monthnav::listItem;

namespace {
constexpr int kStripRows = 3;    // label, value, caption
constexpr int kStripPadY = 6;    // inside the strip, above and below
constexpr int kDashLen = 6;      // a dashed arrow box: dash and gap length
constexpr int kArrowMinW = 96;   // a month arrow holds "<  Nov"

// A 1 px dashed rectangle (the next-month arrow when that month is in the future).
void dashedRect(const GfxRenderer& r, const int x, const int y, const int w, const int h) {
  for (int i = 0; i < w; i += 2 * kDashLen) {
    const int e = std::min(i + kDashLen, w) - 1;
    r.drawLine(x + i, y, x + e, y, true);
    r.drawLine(x + i, y + h - 1, x + e, y + h - 1, true);
  }
  for (int i = 0; i < h; i += 2 * kDashLen) {
    const int e = std::min(i + kDashLen, h) - 1;
    r.drawLine(x, y + i, x, y + e, true);
    r.drawLine(x + w - 1, y + i, x + w - 1, y + e, true);
  }
}
}  // namespace

HabitDetailActivity::HabitDetailActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, std::string habitId)
    : Activity("HabitDetail", renderer, mappedInput),
      habitId(std::move(habitId)),
      list(records::SdRecordIo::instance()),
      tickLog(records::SdRecordIo::instance()),
      book(tickLog),
      staging(tickLog) {}

void HabitDetailActivity::onEnter() {
  Activity::onEnter();
  loaded = list.load();
  book.clear();
  status = nullptr;
  if (!isHabitUsable()) {
    LOG_ERR("HABIT", "Habit not found or Habits file unreadable");
    status = tr(STR_HABITS_LOAD_FAILED);
    requestUpdate();
    return;
  }
  refreshToday();
  if (today.valid) {
    int y = 0;
    int m = 0;
    int d = 0;
    tasks::civilOfDay(today.today, y, m, d);
    cal.setMonth(y, m);
    book.ticked(habitId, today.today);  // reads the shown month's file now, not on the render task
  } else {
    status = tr(STR_HABITS_ASK_DATE);
  }
  const Streaks s = computeStreaks(book, today);
  streak = s.current;
  best = s.best;
  requestUpdate();
}

void HabitDetailActivity::refreshToday() {
  today = habits::localDayContext();
  newestTick = today.valid ? book.newestDay(today.today) : habits::kNoDay;
}

HabitDetailActivity::Streaks HabitDetailActivity::computeStreaks(habits::TickBook& from, const tasks::DayContext& at) {
  Streaks s;
  const habits::Habit* habit = list.find(habitId);
  if (habit == nullptr) return s;
  s.best = habit->best;
  if (!at.valid) return s;
  from.resetFailure();
  const habits::TickedFn ticked = [&](int64_t d) { return from.ticked(habitId, d); };
  s.current = habits::currentStreak(ticked, at.today);
  s.best = std::max(s.best, s.current);
  if (from.readFailed()) LOG_ERR("HABIT", "Could not read the Ticks for the streak");
  return s;
}

// Re-reads the Day. When it changed since the screen was drawn, redraws and returns true: the caller drops
// its tap. No timer: only on entry and before a tap.
bool HabitDetailActivity::dayRolledOver() {
  const tasks::DayContext drawn = today;
  const tasks::DayContext fresh = habits::localDayContext();  // just the clock: no file is read for this
  if (!tasks::dayChanged(drawn, fresh)) {
    RenderLock lock(*this);
    today = fresh;
    return false;
  }
  // A new Day (or the clock was just set): look for the newest Tick and the streaks again. The files are
  // read into the spare book before the lock is taken; the shown month goes in last so it stays cached.
  int newYear = cal.year();
  int newMonth = cal.month();
  if (fresh.valid && newYear == 0) {
    int d = 0;
    tasks::civilOfDay(fresh.today, newYear, newMonth, d);
  }
  staging.clear();
  const int64_t newest = fresh.valid ? staging.newestDay(fresh.today) : habits::kNoDay;
  const Streaks s = computeStreaks(staging, fresh);
  if (fresh.valid && newYear != 0) staging.ticked(habitId, tasks::dayOfCivil(newYear, newMonth, 1));
  {
    RenderLock lock(*this);
    today = fresh;
    newestTick = newest;
    status = today.valid ? nullptr : tr(STR_HABITS_ASK_DATE);
    if (newYear != 0) cal.setMonth(newYear, newMonth);
    streak = s.current;
    best = s.best;
    book.swap(staging);
  }
  requestUpdate();
  return true;
}

HabitDetailActivity::Layout HabitDetailActivity::layout() {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const int pageWidth = renderer.getScreenWidth();
  const int pageHeight = renderer.getScreenHeight();
  const int lineHeight = renderer.getLineHeight(UI_10_FONT_ID);
  Layout l;
  l.left = metrics.contentSidePadding;
  l.width = pageWidth - 2 * l.left;
  // The stat strip: Streak, Best and this month's Days ticked, split by 1 px rules. The link is in the header.
  l.stripY = metrics.topPadding + metrics.headerHeight + metrics.verticalSpacing * 2;
  l.stripH = renderer.getLineHeight(SMALL_FONT_ID) * (kStripRows - 1) + lineHeight + kStripPadY * 2;
  l.navY = l.stripY + l.stripH + metrics.verticalSpacing * 2;
  l.navH = std::max(lineHeight * 2, 52);
  l.arrowW = std::max(l.navH, kArrowMinW);
  l.weekdayY = l.navY + l.navH;
  const int weekdayH = lineHeight + 8;
  const int gridY = l.weekdayY + weekdayH;
  const int bottom = pageHeight - metrics.buttonHintsHeight - lineHeight - metrics.verticalSpacing * 2;
  cal.layout(l.left, l.width, gridY, bottom - gridY, 24);
  return l;
}

habits::MonthArrow HabitDetailActivity::arrowFor(const int delta) const {
  int todayYear = 0;
  int todayMonth = 1;
  int d = 0;
  tasks::civilOfDay(today.today, todayYear, todayMonth, d);
  return habits::neighbourMonth(cal.year(), cal.month(), delta, todayYear, todayMonth);
}

// The stat strip: Streak, Best and the shown month's Days ticked, split by 1 px rules. Its month numbers come
// from the shown month's cached Tick file, the same data the grid below draws.
void HabitDetailActivity::drawStrip(const Layout& l) {
  const int smallH = renderer.getLineHeight(SMALL_FONT_ID);
  const int lineH = renderer.getLineHeight(UI_10_FONT_ID);
  renderer.drawLine(l.left, l.stripY, l.left + l.width - 1, l.stripY, true);
  renderer.drawLine(l.left, l.stripY + l.stripH - 1, l.left + l.width - 1, l.stripY + l.stripH - 1, true);

  char monthName[24];
  listItem(tr(STR_HABITS_MONTHS), cal.month() - 1, monthName, sizeof(monthName));
  const habits::MonthStats ms = habits::monthStats(cal.year(), cal.month(), today.today,
                                                   [&](int64_t d) { return book.ticked(habitId, d); });
  const char* const labels[3] = {tr(STR_HABITS_STREAK_LABEL), tr(STR_HABITS_BEST_LABEL), monthName};
  const char* const captions[3] = {tr(STR_HABITS_DAYS_NOW), tr(STR_HABITS_DAYS), tr(STR_HABITS_DAYS_TICKED)};
  char values[3][16];
  snprintf(values[0], sizeof(values[0]), "%u", static_cast<unsigned>(streak));
  snprintf(values[1], sizeof(values[1]), "%u", static_cast<unsigned>(best));
  snprintf(values[2], sizeof(values[2]), "%u/%u", static_cast<unsigned>(ms.ticked), static_cast<unsigned>(ms.daysSoFar));

  const int colW = l.width / 3;
  for (int i = 0; i < 3; ++i) {
    const int x = l.left + i * colW;
    const int w = i == 2 ? l.left + l.width - x : colW;
    if (i > 0) renderer.drawLine(x, l.stripY, x, l.stripY + l.stripH - 1, true);
    char label[32];
    flyleafstyle::asciiCapitals(labels[i], label, sizeof(label));
    flyleafstyle::fitInPlace(renderer, SMALL_FONT_ID, EpdFontFamily::REGULAR, label, sizeof(label), w - 8);
    char caption[32];
    flyleafstyle::fitInto(renderer, SMALL_FONT_ID, EpdFontFamily::REGULAR, captions[i], w - 8, caption,
                          sizeof(caption));
    int y = l.stripY + kStripPadY;
    drawCentered(renderer, SMALL_FONT_ID, x, y, w, smallH, label, true, EpdFontFamily::REGULAR);
    y += smallH;
    drawCentered(renderer, UI_10_FONT_ID, x, y, w, lineH, values[i], true, EpdFontFamily::BOLD);
    y += lineH;
    drawCentered(renderer, SMALL_FONT_ID, x, y, w, smallH, caption, true, EpdFontFamily::REGULAR);
  }
}

// "<  Nov"   December 2026   "Jan  >": framed arrows naming the neighbouring months. The next-month arrow is dashed
// when that month is in the future (and then does nothing).
void HabitDetailActivity::drawMonthRow(const Layout& l) {
  char name[24];
  char shortName[8];
  char text[24];
  const auto arrowLabel = [&](const habits::MonthArrow& a, const bool before) {
    listItem(tr(STR_HABITS_MONTHS), a.month - 1, name, sizeof(name));
    habits::shortMonthName(name, shortName, sizeof(shortName));
    snprintf(text, sizeof(text), before ? "<  %s" : "%s  >", shortName);
  };
  const int rightX = l.left + l.width - l.arrowW;

  arrowLabel(arrowFor(-1), true);
  renderer.drawRoundedRect(l.left, l.navY, l.arrowW, l.navH, 2, 8, true);
  drawCentered(renderer, UI_10_FONT_ID, l.left, l.navY, l.arrowW, l.navH, text, true, EpdFontFamily::BOLD);

  const habits::MonthArrow next = arrowFor(1);
  arrowLabel(next, false);
  if (next.future) {
    dashedRect(renderer, rightX, l.navY, l.arrowW, l.navH);
  } else {
    renderer.drawRoundedRect(rightX, l.navY, l.arrowW, l.navH, 2, 8, true);
  }
  drawCentered(renderer, UI_10_FONT_ID, rightX, l.navY, l.arrowW, l.navH, text, true,
               next.future ? EpdFontFamily::REGULAR : EpdFontFamily::BOLD);

  listItem(tr(STR_HABITS_MONTHS), cal.month() - 1, name, sizeof(name));
  snprintf(text, sizeof(text), "%s %d", name, cal.year());
  drawCentered(renderer, UI_10_FONT_ID, l.left + l.arrowW, l.navY, l.width - 2 * l.arrowW, l.navH, text, true,
               EpdFontFamily::BOLD);
}

void HabitDetailActivity::changeMonth(int delta) {
  if (!today.valid || cal.year() == 0) return;
  if (delta > 0 && arrowFor(1).future) return;  // no month after the current one
  int year = cal.year();
  int month = cal.month();
  calendar::shiftMonth(year, month, delta);
  // Read that month's file into the spare book first, then swap it in under the lock.
  staging.clear();
  staging.ticked(habitId, tasks::dayOfCivil(year, month, 1));
  {
    RenderLock lock(*this);
    cal.setMonth(year, month);
    status = nullptr;
    book.swap(staging);
  }
  requestUpdate();
}

void HabitDetailActivity::tapDay(const int64_t dayToChange) {
  habits::TickResult result;
  {
    RenderLock lock(*this);
    const bool on =
        !book.ticked(habitId, dayToChange);  // the cache is shared with the render task: read and write in one lock
    result = habits::setTick(list, book, habitId, dayToChange, on, /*automatic=*/false, today, newestTick,
                             esp_random() & 0x3FFFFFFFu);
    // The status is set before the lock is released, so a render never shows the old one with the new Tick.
    switch (result) {
      case habits::TickResult::Ok:
        if (on && (newestTick == habits::kNoDay || dayToChange > newestTick)) newestTick = dayToChange;
        status = nullptr;
        break;
      case habits::TickResult::ClockUnset:
      case habits::TickResult::ClockBehind:
        status = tr(STR_HABITS_ASK_DATE);
        break;
      case habits::TickResult::ReadFailed:
      case habits::TickResult::SaveFailed:
      case habits::TickResult::OutOfMemory:
        status = tr(STR_HABITS_SAVE_FAILED);
        break;
      case habits::TickResult::NotFound:
      case habits::TickResult::Future:
      case habits::TickResult::BeforeStart:
        break;
    }
  }
  if (result == habits::TickResult::Ok) {
    // The streaks read other months' files, so they are read into the spare book outside the lock.
    staging.clear();
    const Streaks s = computeStreaks(staging, today);
    RenderLock lock(*this);
    streak = s.current;
    best = s.best;
  }
  requestUpdate();
}

void HabitDetailActivity::handleTap(const int x, const int y) {
  if (!today.valid || cal.year() == 0) return;
  // layout() writes the shared calendar geometry, so the snapshot and the hit test share one lock. It is released
  // before changeMonth() / tapDay(), which take their own.
  int delta = 0;
  bool onNav = false;
  int64_t day = 0;
  bool onDay = false;
  {
    RenderLock lock(*this);
    const Layout l = layout();
    onNav = monthnav::hit({l.left, l.width, l.navY, l.navH, l.arrowW}, x, y, delta);
    if (!onNav) {
      const int dom = cal.dayAt(x, y);
      if (dom != 0) {
        day = cal.dayOf(dom);
        onDay = true;
      }
    }
  }
  if (onNav) {
    if (delta != 0) changeMonth(delta);  // changeMonth ignores the future arrow
    return;
  }
  if (onDay) tapDay(day);
}

void HabitDetailActivity::loop() {
  if (mappedInput.wasPressed(MappedInputManager::Button::Back)) {
    finish();
    return;
  }
  if (!isHabitUsable()) return;
  if (mappedInput.wasPressed(MappedInputManager::Button::Left)) {
    if (!dayRolledOver()) changeMonth(-1);
    return;
  }
  if (mappedInput.wasPressed(MappedInputManager::Button::Right)) {
    if (!dayRolledOver()) changeMonth(1);
    return;
  }
  int x = 0;
  int y = 0;
  if (mappedInput.wasScreenTapped(x, y)) {
    if (dayRolledOver()) return;  // the screen moved under the finger: redraw first, ignore this tap
    handleTap(x, y);
  }
}

void HabitDetailActivity::render(RenderLock&&) {
  renderer.clearScreen();
  const auto& metrics = UITheme::getInstance().getMetrics();
  const int pageWidth = renderer.getScreenWidth();
  const int lineHeight = renderer.getLineHeight(UI_10_FONT_ID);
  const habits::Habit* habit = isHabitUsable() ? list.find(habitId) : nullptr;

  char link[48] = "";  // "20 min read", on the right of the header when the Habit has a link
  if (habit != nullptr) {
    if (habit->link == habits::Link::Reading) {
      snprintf(link, sizeof(link), tr(STR_HABITS_LINK_READ_SHORT), static_cast<unsigned>(habit->amount));
    } else if (habit->link == habits::Link::Focus) {
      snprintf(link, sizeof(link), tr(STR_HABITS_LINK_FOCUS_SHORT), static_cast<unsigned>(habit->amount));
    } else if (habit->link == habits::Link::Expense) {
      snprintf(link, sizeof(link), "%s", tr(STR_HABITS_LINK_EXPENSE_SHORT));
    }
  }
  GUI.drawHeader(renderer, Rect{0, metrics.topPadding, pageWidth, metrics.headerHeight},
                 habit != nullptr ? habit->title.c_str() : tr(STR_HABITS_TITLE), link[0] != '\0' ? link : nullptr);

  const Layout l = layout();
  if (habit != nullptr) {
    if (today.valid && cal.year() != 0) {
      drawStrip(l);
      drawMonthRow(l);

      for (int c = 0; c < 7; ++c) {
        char wd[8];
        listItem(tr(STR_HABITS_WEEKDAYS), c, wd, sizeof(wd));
        drawCentered(renderer, UI_10_FONT_ID, cal.gridX() + c * cal.cellW(), l.weekdayY, cal.cellW(), lineHeight + 8,
                     wd, true, EpdFontFamily::REGULAR);
      }

      cal.forEachCell([&](const int dom, const int64_t d, const calendar::CellRect& r) {
        const bool ticked = book.ticked(habitId, d);
        if (ticked) renderer.fillRect(r.x + 4, r.y + 4, r.w - 8, r.h - 8, true);
        if (d == today.today) renderer.drawRect(r.x + 1, r.y + 1, r.w - 2, r.h - 2, 2, true);
        char number[8];
        snprintf(number, sizeof(number), "%d", dom);
        drawCentered(renderer, UI_10_FONT_ID, r.x, r.y, r.w, r.h, number, !ticked,
                     d == today.today ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR);
      });
    }
  }

  if (status != nullptr) {
    const int y = renderer.getScreenHeight() - metrics.buttonHintsHeight - lineHeight - metrics.verticalSpacing;
    const std::string fitted = renderer.truncatedText(UI_10_FONT_ID, status, l.width, EpdFontFamily::REGULAR);
    renderer.drawText(UI_10_FONT_ID, l.left, y, fitted.c_str(), true, EpdFontFamily::REGULAR);
  }

  const auto labels = mappedInput.mapLabels(tr(STR_BACK), "", "<", ">");
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
  renderer.displayBuffer();  // default (fast) refresh: a tap never forces a full-screen refresh
}
