#pragma once

#include <cstdint>
#include <functional>
#include <string>

#include "HabitList.h"
#include "HabitRules.h"
#include "HabitStreak.h"
#include "TickLog.h"

// Ticking a Habit, by hand or automatically, and keeping its stored best streak right. Pure (host-tested in
// test/habits): the screens, the Linked Habit check and the tests all go through these two functions. Every
// call writes only when something changes: one Tick line, plus the Habit Record when the best streak moves.
namespace habits {

enum class TickResult : uint8_t {
  Ok,
  NotFound,
  ClockUnset,   // no date: ask for it, record nothing
  ClockBehind,  // the clock is earlier than the newest Tick: ask for the date
  Future,
  BeforeStart,
  ReadFailed,  // a Tick file could not be read: nothing was changed
  SaveFailed,
  OutOfMemory,
};

// Adds or removes a Tick of `habitId` on `day`. `ctx` is the current Day (built from the clock), `newestTickDay`
// the newest Tick Day on file (TickBook::newestDay; kNoDay for none). Ticking a ticked Day or un-ticking an
// unticked one is Ok and writes nothing. Streaks are measured as of ctx.today.
TickResult setTick(HabitList& list, TickBook& book, const std::string& habitId, int64_t day, bool on, bool automatic,
                   const tasks::DayContext& ctx, int64_t newestTickDay, uint32_t random);

// Where a Day's session totals come from (firmware: the Reading and Focus logs, one Day's bounds).
struct DayTotals {
  std::function<bool(int64_t day, uint32_t& minutes)> readMinutes;      // false = could not read
  std::function<bool(int64_t day, uint32_t& sessions)> focusCompleted;  // false = could not read
};

// Runs after a Reading Session (kind = Reading) or a Focus Session (kind = Focus) was saved; never on a timer.
// Checks only the Habits linked to that kind, for the Day the session STARTED in (a session over midnight
// counts for the Day before), and ticks those that reached their amount and have no Tick or held one.
// Returns how many Habits were ticked.
size_t applyLinkedHabits(HabitList& list, TickBook& book, Link kind, int64_t sessionStart, const tasks::DayContext& ctx,
                         const DayTotals& totals, uint32_t random);

// Runs after an Expense was saved on `day` (a new Expense, or one moved onto that Day; never on a timer). Ticks the
// Habits linked to Expenses that have no Tick on `day` and no held undo: the first Expense of a Day is enough.
// A Day in the future or before the Habit existed is left alone. Returns how many Habits were ticked.
size_t applyExpenseLinkedHabits(HabitList& list, TickBook& book, int64_t day, const tasks::DayContext& ctx,
                                uint32_t random);

}  // namespace habits
