#pragma once

#include <TrustedTime.h>

#include <cstdint>
#include <ctime>

#include "tasks/TaskRules.h"

// Firmware glue (not host-built): the current Day from the trusted clock and the device time zone. Read when
// a screen opens and before each tap, never on a timer.
namespace habits {

inline tasks::DayContext localDayContext() {
  const int64_t now = trustedtime::trustedNow();
  int32_t offset = 0;
  if (now > 0) {
    const time_t epoch = static_cast<time_t>(now);
    struct tm local{};
    if (localtime_r(&epoch, &local) != nullptr) offset = static_cast<int32_t>(local.tm_gmtoff);
  }
  return tasks::makeDayContext(now, offset);
}

// The local midnight (as a UTC epoch) that starts the Day `daysBack` Days before the one containing `epoch`
// (negative: after). Day bounds for the Reading and Focus queries.
inline int64_t localMidnight(int64_t epoch, int daysBack) {
  const time_t t = static_cast<time_t>(epoch);
  struct tm local{};
  if (localtime_r(&t, &local) == nullptr) return epoch - (epoch % 86400) - static_cast<int64_t>(daysBack) * 86400;
  local.tm_hour = 0;
  local.tm_min = 0;
  local.tm_sec = 0;
  local.tm_mday -= daysBack;
  local.tm_isdst = -1;
  return static_cast<int64_t>(mktime(&local));
}

}  // namespace habits
