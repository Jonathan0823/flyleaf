#include "Day.h"

#include <ctime>

#include "util/LocalUtcOffset.h"

namespace localday {

tasks::DayContext contextAt(const int64_t utcNow) {
  return tasks::makeDayContext(utcNow, localUtcOffsetSeconds(utcNow));
}

int64_t dayOf(const int64_t utcEpoch) { return tasks::dayOf(utcEpoch, localUtcOffsetSeconds(utcEpoch)); }

int64_t startOfDay(const int64_t day) {
  int year = 0, month = 0, dayOfMonth = 0;
  tasks::civilOfDay(day, year, month, dayOfMonth);
  struct tm local{};
  local.tm_year = year - 1900;
  local.tm_mon = month - 1;
  local.tm_mday = dayOfMonth;
  local.tm_isdst = -1;  // let the zone rules decide whether daylight saving applies at that midnight
  const time_t epoch = mktime(&local);
  if (epoch == static_cast<time_t>(-1)) return day * 86400;  // the zone could not resolve it: read it as UTC
  return static_cast<int64_t>(epoch);
}

DayBounds boundsOfDay(const int64_t day) { return {startOfDay(day), startOfDay(day + 1)}; }

DayBounds boundsAt(const int64_t utcEpoch) { return boundsOfDay(dayOf(utcEpoch)); }

bool changed(const tasks::DayContext& drawn, const tasks::DayContext& current) {
  return tasks::dayChanged(drawn, current);
}

}  // namespace localday
