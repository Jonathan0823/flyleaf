#include "util/WallClock.h"

#include <Arduino.h>
#include <HalClock.h>
#include <TrustedTime.h>

#include <cstdint>
#include <cstdio>

#include "focus/FocusService.h"

namespace wallclock {

bool localNow(struct tm& out) {
  if (halClock.isAvailable() && halClock.localTime(out)) return true;
  const int64_t now = FocusService::now();  // the trusted system clock, 0 while unset
  if (now == 0) return false;
  const time_t epoch = static_cast<time_t>(now);
  return localtime_r(&epoch, &out) != nullptr;
}

bool formatNow(char* buf, const size_t size, const bool use12Hour) {
  if (size < (use12Hour ? 9u : 6u)) return false;
  struct tm local{};
  if (!localNow(local)) return false;
  if (use12Hour) {
    int hour12 = local.tm_hour % 12;
    if (hour12 == 0) hour12 = 12;
    snprintf(buf, size, "%d:%02d %s", hour12, local.tm_min, local.tm_hour >= 12 ? "PM" : "AM");
  } else {
    snprintf(buf, size, "%02d:%02d", local.tm_hour, local.tm_min);
  }
  return true;
}

void syncSystemClock() {
#ifndef SIMULATOR  // the simulator runs on the host clock
  constexpr unsigned long SYNC_PERIOD_MS = 60000;
  static unsigned long lastSyncMs = 0;
  static bool synced = false;
  const unsigned long now = millis();
  if (synced && now - lastSyncMs < SYNC_PERIOD_MS) return;
  synced = true;
  lastSyncMs = now;
  time_t rtcEpoch = 0;
  if (halClock.readUtc(rtcEpoch)) trustedtime::resync(static_cast<int64_t>(rtcEpoch));
#endif
}

}  // namespace wallclock
