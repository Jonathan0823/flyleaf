#pragma once

#include <cstdint>
#include <ctime>

// The configured timezone's UTC offset in seconds at the given epoch (0 when unknown).
// newlib's struct tm has no tm_gmtoff, so derive it: read the UTC fields as local time and
// compare. Matches the zone applied by localtime_r (see util/Timezones.h).
inline int32_t localUtcOffsetSeconds(int64_t epochSeconds) {
  if (epochSeconds <= 0) return 0;
  const time_t epoch = static_cast<time_t>(epochSeconds);
  struct tm local{};
  struct tm utc{};
  if (localtime_r(&epoch, &local) == nullptr || gmtime_r(&epoch, &utc) == nullptr) return 0;
  utc.tm_isdst = local.tm_isdst;
  const time_t asLocal = mktime(&utc);
  if (asLocal == static_cast<time_t>(-1)) return 0;
  return static_cast<int32_t>(epoch - asLocal);
}
