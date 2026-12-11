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

// One Habit's calendar (#61), opened by holding a Habit on the Today screen: a stat strip (current streak, best
// streak, the shown month's Days ticked / Days so far), a month row with framed arrows naming the neighbouring
// months (the next-month arrow is dashed and inert when that month is in the future) and a one-month calendar,
// with the Habit's link on the right of the header (#160). Ticked Days are filled, today has an outline. Tap a past Day (back to the Day the
// Habit was created) to add or remove its Tick; future Days can't be edited. Previous / next month by the
// on-screen arrows (or the Left / Right buttons). The grid and its hit-testing are the shared
// calendar::MonthCalendar (#99); this screen only draws each Day cell and ticks the tapped Day.
//
// Battery: nothing runs on a timer. The calendar reads only the shown month's Tick file (cached, so a month is
// read once); the streak is read when the screen opens and after an edit, not when paging months. The Day is
// re-checked on entry and before each tap: when it changed the screen redraws and ignores that tap. A tap
// redraws once (a partial refresh) and writes one Tick line.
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

  Layout layout();  // also places the shared calendar grid
  habits::MonthArrow arrowFor(int delta) const;  // the neighbouring month an arrow leads to
  void drawStrip(const Layout& l);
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
