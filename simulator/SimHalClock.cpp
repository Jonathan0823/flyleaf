#include <SimHalClock.h>

#include <cstdio>

namespace simflyleaf {

bool formatEpoch(char* buf, size_t bufSize, time_t utcEpoch, bool use12Hour) {
  if (bufSize < (use12Hour ? 9u : 6u)) return false;
  struct tm local;
  if (localtime_r(&utcEpoch, &local) == nullptr) return false;
  if (use12Hour) {
    const bool pm = local.tm_hour >= 12;
    int hour12 = local.tm_hour % 12;
    if (hour12 == 0) hour12 = 12;
    snprintf(buf, bufSize, "%d:%02d %s", hour12, local.tm_min, pm ? "PM" : "AM");
  } else {
    snprintf(buf, bufSize, "%02d:%02d", local.tm_hour, local.tm_min);
  }
  return true;
}

}  // namespace simflyleaf
