#include "Day.h"

#include <algorithm>

#include "util/LocalUtcOffset.h"

namespace localday {

tasks::DayContext contextAt(const int64_t utcNow) {
  return tasks::makeDayContext(utcNow, localUtcOffsetSeconds(utcNow));
}

int64_t dayOf(const int64_t utcEpoch) { return tasks::dayOf(utcEpoch, localUtcOffsetSeconds(utcEpoch)); }

int64_t startOfDay(const int64_t day) {
  // Not mktime: some zones change their clocks at midnight, so 00:00 can happen twice or not at all. Try the offsets
  // in force on either side and take the first moment that falls in the Day.
  const int64_t utcMidnight = day * 86400;
  const int64_t a = utcMidnight - localUtcOffsetSeconds(utcMidnight - 86400);
  const int64_t b = utcMidnight - localUtcOffsetSeconds(utcMidnight + 86400);
  const int64_t first = std::min(a, b);
  return dayOf(first) == day ? first : std::max(a, b);
}

DayBounds boundsOfDay(const int64_t day) { return {startOfDay(day), startOfDay(day + 1)}; }

DayBounds boundsAt(const int64_t utcEpoch) { return boundsOfDay(dayOf(utcEpoch)); }

bool changed(const tasks::DayContext& drawn, const tasks::DayContext& current) {
  return tasks::dayChanged(drawn, current);
}

}  // namespace localday
