#pragma once

#include <cstdint>
#include <string>

#include "activities/Activity.h"
#include "calendar/MonthCalendar.h"
#include "habits/HabitCalendarView.h"
#include "habits/HabitList.h"
#include "habits/HabitTicker.h"
#include "habits/TickLog.h"
#include "tasks/TaskRules.h"

// One Habit's calendar: a stat strip, a month row with the neighbouring months, and a one-month grid
// (calendar::MonthCalendar). Tap a past Day to add or remove its Tick. Reads only the shown month's Tick file; nothing
// runs on a timer.
class HabitDetailActivity final : public Activity {
 public:
  // No timers or background work while idle: long idle light sleep is safe.
  bool allowsLongIdleSleep() const override { return true; }
  HabitDetailActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, std::string habitId);

  void onEnter() override;
  void loop() override;
  void render(RenderLock&&) override;

 private:
  struct Layout {
    int left = 0;   // content left edge
    int width = 0;  // content width
    int navY = 0;   // month row
    int navH = 0;
    int arrowW = 0;  // width of each arrow button
    int weekdayY = 0;
    int stripY = 0;  // the stat strip: Streak, Best, this month's Days ticked
    int stripH = 0;
  };

  Layout layout();                               // also places the shared calendar grid
  habits::MonthArrow arrowFor(int delta) const;  // the neighbouring month an arrow leads to
  bool drawStrip(const Layout& l);               // false when the shown month could not be read
  void drawMonthRow(const Layout& l);
  bool dayRolledOver();
  void refreshToday();  // the clock, the Day, the newest Tick
  struct Streaks {
    uint32_t current = 0;
    uint32_t best = 0;
  };
  // Current and best streak, read from `from` (the month files a streak needs are loaded into it). Called
  // without the render lock; the result is stored under the lock.
  Streaks computeStreaks(habits::TickBook& from, const tasks::DayContext& at);
  void changeMonth(int delta);
  void handleTap(int x, int y);
  void tapDay(int64_t dayToChange);
  bool isHabitUsable() const { return loaded && list.find(habitId) != nullptr; }

  std::string habitId;
  habits::HabitList list;
  habits::TickLog tickLog;
  habits::TickBook book;     // what the screen draws: changed only under the render lock
  habits::TickBook staging;  // files are read into this one outside the lock, then swapped with `book`
  tasks::DayContext today;
  int64_t newestTick = habits::kNoDay;
  calendar::MonthCalendar cal;  // the shown month (year() == 0 until the clock is known)
  uint32_t streak = 0;
  uint32_t best = 0;
  bool loaded = false;
  const char* status = nullptr;  // a translated message under the calendar, or null
};
