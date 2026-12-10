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
#include "components/FlyleafCards.h"
#include "components/FlyleafStyle.h"
#include "components/MonthNavRow.h"
#include "components/UITheme.h"
#include "fontIds.h"
#include "habits/HabitClock.h"
#include "habits/HabitStreak.h"
#include "records/SdRecordIo.h"

using monthnav::drawCentered;
using monthnav::listItem;

namespace {
constexpr int kStreakCards = 2;   // current and best streak
constexpr int kCardGap = 12;      // between the streak cards
constexpr int kCardPadX = 8;      // card text inset
constexpr int kCardPadY = 5;      // card text top inset
constexpr int kCardChromeH = 16;  // card height beyond its two text lines (top and bottom insets)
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
  const habits::Habit* habit = list.find(habitId);
  const bool hasLink = habit != nullptr && habit->link != habits::Link::None;
  int y = metrics.topPadding + metrics.headerHeight + metrics.verticalSpacing * 2;
  if (UITheme::isFlyleaf()) {
    // Two stat cards (current and best streak), then the link line when the Habit has one.
    l.cardsY = y;
    l.cardH = renderer.getLineHeight(SMALL_FONT_ID) + lineHeight + kCardChromeH;
    y += l.cardH + metrics.verticalSpacing;
    if (hasLink) y += lineHeight + metrics.verticalSpacing;
  } else {
    y += (hasLink ? 3 : 2) * (lineHeight + metrics.verticalSpacing);
  }
  y += metrics.verticalSpacing;
  l.navY = y;
  l.navH = std::max(lineHeight * 2, 52);
  l.arrowW = std::max(l.navH, 72);
  l.weekdayY = l.navY + l.navH;
  const int weekdayH = lineHeight + 8;
  const int gridY = l.weekdayY + weekdayH;
  const int bottom = pageHeight - metrics.buttonHintsHeight - lineHeight - metrics.verticalSpacing * 2;
  cal.layout(l.left, l.width, gridY, bottom - gridY, 24);
  return l;
}

void HabitDetailActivity::changeMonth(int delta) {
  if (!today.valid || cal.year() == 0) return;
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
    if (delta != 0) changeMonth(delta);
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

  GUI.drawHeader(renderer, Rect{0, metrics.topPadding, pageWidth, metrics.headerHeight},
                 habit != nullptr ? habit->title.c_str() : tr(STR_HABITS_TITLE), nullptr);

  const Layout l = layout();
  if (habit != nullptr) {
    int y = metrics.topPadding + metrics.headerHeight + metrics.verticalSpacing * 2;
    char line[64];
    const auto drawLine = [&](const char* text, const EpdFontFamily::Style style) {
      const std::string fitted = renderer.truncatedText(UI_10_FONT_ID, text, l.width, style);
      renderer.drawText(UI_10_FONT_ID, l.left, y, fitted.c_str(), true, style);
      y += lineHeight + metrics.verticalSpacing;
    };
    if (l.cardH > 0) {
      // One card each for the current and the best streak, label over a bold value.
      const int smallH = renderer.getLineHeight(SMALL_FONT_ID);
      const char* const formats[2] = {tr(STR_HABITS_CURRENT_STREAK), tr(STR_HABITS_BEST_STREAK)};
      const unsigned values[2] = {static_cast<unsigned>(streak), static_cast<unsigned>(best)};
      for (int i = 0; i < kStreakCards; ++i) {
        const flyleafcards::Column c = flyleafcards::column(l.left, l.width, kCardGap, kStreakCards, i);
        snprintf(line, sizeof(line), formats[i], values[i]);
        char label[32];
        const char* value = flyleafcards::splitLabelValue(line, label, sizeof(label));
        flyleafstyle::card(renderer, c.x, l.cardsY, c.w, l.cardH, false, flyleafstyle::kSmallCardRadius);
        if (label[0] == '\0') {
          // No "Label:" in this translation: the value alone, centred in the card.
          renderer.drawText(UI_10_FONT_ID, c.x + kCardPadX, l.cardsY + (l.cardH - lineHeight) / 2, value, true,
                            EpdFontFamily::BOLD);
        } else {
          flyleafstyle::labelValue(renderer, c.x + kCardPadX, l.cardsY + kCardPadY, l.cardsY + kCardPadY + smallH,
                                   label, value);
        }
      }
      y = l.cardsY + l.cardH + metrics.verticalSpacing;
    } else {
      snprintf(line, sizeof(line), tr(STR_HABITS_CURRENT_STREAK), static_cast<unsigned>(streak));
      drawLine(line, EpdFontFamily::BOLD);
      snprintf(line, sizeof(line), tr(STR_HABITS_BEST_STREAK), static_cast<unsigned>(best));
      drawLine(line, EpdFontFamily::REGULAR);
    }
    if (habit->link == habits::Link::Reading) {
      snprintf(line, sizeof(line), tr(STR_HABITS_LINKED_READ), static_cast<unsigned>(habit->amount));
      drawLine(line, EpdFontFamily::REGULAR);
    } else if (habit->link == habits::Link::Focus) {
      snprintf(line, sizeof(line), tr(STR_HABITS_LINKED_FOCUS), static_cast<unsigned>(habit->amount));
      drawLine(line, EpdFontFamily::REGULAR);
    } else if (habit->link == habits::Link::Expense) {
      drawLine(tr(STR_HABITS_LINKED_EXPENSE), EpdFontFamily::REGULAR);
    }

    if (today.valid && cal.year() != 0) {
      // Month row: "<"  December 2026  ">"
      monthnav::draw(renderer, {l.left, l.width, l.navY, l.navH, l.arrowW}, cal.year(), cal.month(), true,
                     /*rounded=*/l.cardH > 0);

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
