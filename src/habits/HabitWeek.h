#pragma once

#include <array>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>

#include "HabitStreak.h"

// The 7-Day strip and streak of a Habit, shared by the web API (HabitApi) and the Today screen, so the dots
// and the streak equal the Habit calendar for the same Habit. Pure, host-tested in test/habits. Nothing here reads
// a file: the caller supplies "was this Day ticked?" (the monthly Tick files, one month at a time).
namespace habits {

constexpr int kWeekDays = 7;

struct WeekStrip {
  std::array<bool, kWeekDays> ticked{};  // oldest first; the last entry is today
  uint32_t streak = 0;                   // currentStreak as of today
};

WeekStrip weekStrip(const TickedFn& ticked, int64_t today);

// The Habits still left today for the folded Today section: the titles of the unticked ones, in order, joined with
// ", ", written NUL-terminated into `out` (no allocation). A list longer than `out` is cut at a character boundary
// and ends in "\xE2\x80\xA6". Empty when every Habit is ticked (or there are none). `titles` and `tickedToday` have
// the same length.
void leftToday(std::span<const std::string_view> titles, std::span<const bool> tickedToday, std::span<char> out);

}  // namespace habits
