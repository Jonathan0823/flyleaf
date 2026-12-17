#pragma once

#include <cstdint>

#include "tasks/TaskRules.h"

// Which weekday opens the week (the "Week starts on" setting). Only display order and week boundaries move: saved
// data keeps Monday = 0 (see tasks::weekdayOfDay), so no record format changes. Pure, host-tested in test/calendar.
namespace calendar {

// Values of CrossPointSettings::weekStart. Append only: they are saved in the settings file.
constexpr uint8_t kWeekStartMonday = 0;
constexpr uint8_t kWeekStartSunday = 1;
constexpr uint8_t kWeekStartSaturday = 2;
constexpr uint8_t kWeekStartCount = 3;

// The weekday (Monday = 0 ... Sunday = 6) that opens the week for a setting value; Monday for an unknown one.
constexpr int firstWeekday(const uint8_t setting) {
  return setting == kWeekStartSunday ? 6 : (setting == kWeekStartSaturday ? 5 : 0);
}

// The display column (0..6) of a weekday (Monday = 0) in a week that opens on `first`.
constexpr int columnOf(const int weekday, const int first) { return ((weekday - first) % 7 + 7) % 7; }

// The weekday (Monday = 0) shown in a display column of a week that opens on `first`.
constexpr int weekdayAt(const int column, const int first) { return (first + column) % 7; }

// The first Day of the week holding `day`.
inline int64_t weekStartOf(const int64_t day, const int first) {
  return day - columnOf(tasks::weekdayOfDay(day), first);
}

}  // namespace calendar
