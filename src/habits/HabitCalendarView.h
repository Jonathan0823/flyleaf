#pragma once

#include <cstddef>
#include <cstdint>

#include "HabitStreak.h"

// Numbers for the Habit calendar's stat strip and month row (#160). Pure, host-tested in test/habits. Nothing
// here reads a file: the caller supplies "was this Day ticked?" (the shown month's Tick file).
namespace habits {

// The strip's third column: Days ticked / Days so far in one month.
struct MonthStats {
  uint32_t ticked = 0;
  uint32_t daysSoFar = 0;  // Days of the month up to and including today: all of a past month, none of a future one
};

// Ticked Days among those counted by daysSoFar, so the strip always equals what the grid shows.
MonthStats monthStats(int year, int month, int64_t today, const TickedFn& ticked);

// The month an arrow of the month row leads to. `future` is true when it lies after today's month: its arrow is
// drawn dashed and does nothing.
struct MonthArrow {
  int year = 0;
  int month = 1;  // 1..12
  bool future = false;
};

MonthArrow neighbourMonth(int year, int month, int delta, int todayYear, int todayMonth);

// The first three letters of a month name (never cutting inside a UTF-8 letter), copied into `out`.
void shortMonthName(const char* name, char* out, size_t outSize);

}  // namespace habits
