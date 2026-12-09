#include "HabitDetailActivity.h"

#include <GfxRenderer.h>
#include <I18n.h>
#include <Logging.h>
#include <esp_random.h>

#include <algorithm>
#include <cstdio>
#include <cstring>

#include "MappedInputManager.h"
#include "components/UITheme.h"
#include "fontIds.h"
#include "habits/HabitClock.h"
#include "habits/HabitStreak.h"
#include "records/SdRecordIo.h"

namespace {

// The `index`-th item (0-based) of a comma separated translation, copied into `out`.
void listItem(const char* csv, int index, char* out, size_t outSize) {
  out[0] = '\0';
  const char* p = csv;
  for (int i = 0; i < index && p != nullptr; ++i) {
    p = strchr(p, ',');
    if (p != nullptr) ++p;
  }
  if (p == nullptr) return;
  const char* end = strchr(p, ',');
  size_t n = end != nullptr ? static_cast<size_t>(end - p) : strlen(p);
  if (n >= outSize) n = outSize - 1;
  memcpy(out, p, n);
  out[n] = '\0';
}

void drawCentered(const GfxRenderer& renderer, int fontId, int x, int y, int w, int h, const char* text, bool black,
                  EpdFontFamily::Style style) {
  const int tw = renderer.getTextWidth(fontId, text, style);
  const int th = renderer.getLineHeight(fontId);
  renderer.drawText(fontId, x + (w - tw) / 2, y + (h - th) / 2, text, black, style);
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
    int d = 0;
    tasks::civilOfDay(today.today, viewYear, viewMonth, d);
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
  int newYear = viewYear;
  int newMonth = viewMonth;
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
    viewYear = newYear;
    viewMonth = newMonth;
    streak = s.current;
    best = s.best;
    book.swap(staging);
  }
  requestUpdate();
  return true;
}

HabitDetailActivity::Layout HabitDetailActivity::layout() const {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const int pageWidth = renderer.getScreenWidth();
  const int pageHeight = renderer.getScreenHeight();
  const int lineHeight = renderer.getLineHeight(UI_10_FONT_ID);
  Layout l;
  l.left = metrics.contentSidePadding;
  l.width = pageWidth - 2 * l.left;
  const habits::Habit* habit = list.find(habitId);
  const int textLines = (habit != nullptr && habit->link != habits::Link::None) ? 3 : 2;
  int y = metrics.topPadding + metrics.headerHeight + metrics.verticalSpacing * 2;
  y += textLines * (lineHeight + metrics.verticalSpacing) + metrics.verticalSpacing;
  l.navY = y;
  l.navH = std::max(lineHeight * 2, 52);
  l.arrowW = std::max(l.navH, 72);
  l.weekdayY = l.navY + l.navH;
  const int weekdayH = lineHeight + 8;
  l.gridY = l.weekdayY + weekdayH;
  const int bottom = pageHeight - metrics.buttonHintsHeight - lineHeight - metrics.verticalSpacing * 2;
  l.cellW = l.width / 7;
  l.cellH = std::max(24, std::min(l.cellW, (bottom - l.gridY) / 6));
  l.gridX = l.left + (l.width - l.cellW * 7) / 2;
  return l;
}

void HabitDetailActivity::changeMonth(int delta) {
  if (!today.valid || viewYear == 0) return;
  int year = viewYear;
  int month = viewMonth;
  habits::shiftMonth(year, month, delta);
  // Read that month's file into the spare book first, then swap it in under the lock.
  staging.clear();
  staging.ticked(habitId, tasks::dayOfCivil(year, month, 1));
  {
    RenderLock lock(*this);
    viewYear = year;
    viewMonth = month;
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
  if (!today.valid || viewYear == 0) return;
  const Layout l = layout();
  if (y >= l.navY && y < l.navY + l.navH) {
    if (x >= l.left && x < l.left + l.arrowW) changeMonth(-1);
    if (x >= l.left + l.width - l.arrowW && x < l.left + l.width) changeMonth(1);
    return;
  }
  if (y < l.gridY || x < l.gridX || x >= l.gridX + l.cellW * 7) return;
  const int row = (y - l.gridY) / l.cellH;
  const int col = (x - l.gridX) / l.cellW;
  const habits::MonthGrid grid = habits::monthGrid(viewYear, viewMonth);
  const int dayOfMonth = row * 7 + col - grid.firstColumn + 1;
  if (row >= 6 || dayOfMonth < 1 || dayOfMonth > grid.length) return;
  tapDay(grid.firstDay + dayOfMonth - 1);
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
    snprintf(line, sizeof(line), tr(STR_HABITS_CURRENT_STREAK), static_cast<unsigned>(streak));
    drawLine(line, EpdFontFamily::BOLD);
    snprintf(line, sizeof(line), tr(STR_HABITS_BEST_STREAK), static_cast<unsigned>(best));
    drawLine(line, EpdFontFamily::REGULAR);
    if (habit->link == habits::Link::Reading) {
      snprintf(line, sizeof(line), tr(STR_HABITS_LINKED_READ), static_cast<unsigned>(habit->amount));
      drawLine(line, EpdFontFamily::REGULAR);
    } else if (habit->link == habits::Link::Focus) {
      snprintf(line, sizeof(line), tr(STR_HABITS_LINKED_FOCUS), static_cast<unsigned>(habit->amount));
      drawLine(line, EpdFontFamily::REGULAR);
    } else if (habit->link == habits::Link::Expense) {
      drawLine(tr(STR_HABITS_LINKED_EXPENSE), EpdFontFamily::REGULAR);
    }

    if (today.valid && viewYear != 0) {
      // Month row: "<"  December 2026  ">"
      char monthName[24];
      listItem(tr(STR_HABITS_MONTHS), viewMonth - 1, monthName, sizeof(monthName));
      char title[48];
      snprintf(title, sizeof(title), "%s %d", monthName, viewYear);
      renderer.drawRect(l.left, l.navY, l.arrowW, l.navH, true);
      renderer.drawRect(l.left + l.width - l.arrowW, l.navY, l.arrowW, l.navH, true);
      drawCentered(renderer, UI_10_FONT_ID, l.left, l.navY, l.arrowW, l.navH, "<", true, EpdFontFamily::BOLD);
      drawCentered(renderer, UI_10_FONT_ID, l.left + l.width - l.arrowW, l.navY, l.arrowW, l.navH, ">", true,
                   EpdFontFamily::BOLD);
      drawCentered(renderer, UI_10_FONT_ID, l.left + l.arrowW, l.navY, l.width - 2 * l.arrowW, l.navH, title, true,
                   EpdFontFamily::BOLD);

      for (int c = 0; c < 7; ++c) {
        char wd[8];
        listItem(tr(STR_HABITS_WEEKDAYS), c, wd, sizeof(wd));
        drawCentered(renderer, UI_10_FONT_ID, l.gridX + c * l.cellW, l.weekdayY, l.cellW, lineHeight + 8, wd, true,
                     EpdFontFamily::REGULAR);
      }

      const habits::MonthGrid grid = habits::monthGrid(viewYear, viewMonth);
      for (int dom = 1; dom <= grid.length; ++dom) {
        const int slot = grid.firstColumn + dom - 1;
        const int cx = l.gridX + (slot % 7) * l.cellW;
        const int cy = l.gridY + (slot / 7) * l.cellH;
        const int64_t d = grid.firstDay + dom - 1;
        const bool ticked = book.ticked(habitId, d);
        if (ticked) renderer.fillRect(cx + 4, cy + 4, l.cellW - 8, l.cellH - 8, true);
        if (d == today.today) renderer.drawRect(cx + 1, cy + 1, l.cellW - 2, l.cellH - 2, 2, true);
        char number[8];
        snprintf(number, sizeof(number), "%d", dom);
        drawCentered(renderer, UI_10_FONT_ID, cx, cy, l.cellW, l.cellH, number, !ticked,
                     d == today.today ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR);
      }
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
