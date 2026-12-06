#pragma once

#include <cstdint>
#include <functional>

// Streak rules and calendar layout for Habits (GLOSSARY.md: Tick). Pure, host-tested in test/habits.
// A streak is consecutive Days with a Tick, ending today or yesterday: while today is still pending the
// streak stays alive. Nothing here reads a file: the caller supplies "was this Day ticked?" and decides
// where the answer comes from (the monthly Tick files, one month at a time).
namespace habits {

using TickedFn = std::function<bool(int64_t day)>;

constexpr int kMaxStreakScan = 3700;  // about ten years: a safety stop for a lookup that never says no

// Days in a row ending today (ticked) or yesterday (today pending). 0 when neither is ticked.
uint32_t currentStreak(const TickedFn& ticked, int64_t today);

// The run of ticked Days that contains `day` (Days after `today` don't count). 0 when `day` isn't ticked.
uint32_t runThrough(const TickedFn& ticked, int64_t day, int64_t today);

// The longest run inside [from, to]. A full scan: only for the rare case below.
uint32_t scanBest(const TickedFn& ticked, int64_t from, int64_t to);

// Best streak after a Tick for `day` was saved (the Tick is already visible to `ticked`).
uint32_t bestAfterTick(uint32_t storedBest, const TickedFn& ticked, int64_t day, int64_t today);

// Best streak after the Tick for a Day was removed (no longer visible to `ticked`). `runBefore` is
// runThrough for that Day measured before the removal. Only a removal from a run as long as the best one
// can lower it; then, and only then, the history from `start` to `today` is scanned.
uint32_t bestAfterRemoval(uint32_t storedBest, uint32_t runBefore, const TickedFn& ticked, int64_t start,
                          int64_t today);

// One month of the calendar.
struct MonthGrid {
  int year = 0;
  int month = 0;         // 1..12
  int length = 0;        // Days in the month
  int firstColumn = 0;   // weekday of the 1st, Monday = 0
  int64_t firstDay = 0;  // the Day of the 1st
  int rows() const { return (firstColumn + length + 6) / 7; }
};
MonthGrid monthGrid(int year, int month);
// The month `delta` months away (may be negative), wrapping the year.
void shiftMonth(int& year, int& month, int delta);

}  // namespace habits
