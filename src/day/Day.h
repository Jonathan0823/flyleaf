#pragma once

#include <cstdint>

#include "tasks/TaskRules.h"

// The one home for "what Day is it?" and "when does this Day start and end?". A Day is the span from one local
// midnight to the next in the process time zone (timezones::applyToClock), so it can last 23 or 25 hours.
// Every function takes the time as an input; reading the trusted clock is day/DayClock.h.
namespace localday {

// The UTC epoch range [from, to) of one Day.
struct DayBounds {
  int64_t from = 0;
  int64_t to = 0;
};

// The Day for a clock reading. `valid` is false while the clock was never set (records::clockIsSane).
tasks::DayContext contextAt(int64_t utcNow);

// The Day holding a moment, using the UTC offset in force at that moment (not today's).
int64_t dayOf(int64_t utcEpoch);

// The UTC epoch of the local midnight that starts `day`.
int64_t startOfDay(int64_t day);

// [start of `day`, start of the next Day).
DayBounds boundsOfDay(int64_t day);

// The bounds of the Day holding a moment.
DayBounds boundsAt(int64_t utcEpoch);

// True when two contexts name a different Day (an unset clock counts as its own "no Day"). A screen compares a
// fresh context against the one it drew from instead of running a timer.
bool changed(const tasks::DayContext& drawn, const tasks::DayContext& current);

}  // namespace localday
