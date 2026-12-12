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

// Adds or removes a Tick of `habitId` on `day`. `ctx` is the current Day (built from the clock). The newest
// Tick Day for the clock-behind check comes from `book` itself (TickBook::newestDay); if it can't be read the
// edit is refused (ReadFailed) and the next call reads again. Ticking a ticked Day or un-ticking an
// unticked one is Ok and writes nothing. Streaks are measured as of ctx.today.
TickResult setTick(HabitList& list, TickBook& book, const std::string& habitId, int64_t day, bool on, bool automatic,
                   const tasks::DayContext& ctx, uint32_t random);

// Where a Day's session totals come from (the Reading and Focus logs, one Day's bounds: habitlinker::totalsFor).
struct DayTotals {
  std::function<bool(int64_t day, uint32_t& minutes)> readMinutes;      // false = could not read
  std::function<bool(int64_t day, uint32_t& sessions)> focusCompleted;  // false = could not read
};

// How much of a Linked Habit's amount a Day has reached: Reading minutes, completed Focus Sessions, or (for an
// Expense) the count of 1 that the save just made. False = could not read.
using AmountFn = std::function<bool(uint32_t& amount)>;

// The one tick loop of the Linked Habit check (habitlinker::check). Ticks the Habits linked to `kind` that reach
// their amount on `day` and have no Tick and no held undo there; setTick refuses a Day in the future or before
// the Habit existed. `amount` is read once, and only when such a Habit exists. Returns how many were ticked.
size_t tickLinkedHabits(HabitList& list, TickBook& book, Link kind, int64_t day, const AmountFn& amount,
                        const tasks::DayContext& ctx, uint32_t random);

}  // namespace habits
