#include "util/WallClock.h"

#include <Arduino.h>
#include <HalClock.h>
#include <TrustedTime.h>
#include <esp_timer.h>

#include <cstdint>
#include <cstdio>

#include "focus/FocusService.h"

namespace wallclock {

bool localNow(struct tm& out) {
  // RTC first, inside the 2025-2099 window trustedtime::adopt() accepts: a reset chip reads 2000.
  if (halClock.isAvailable() && halClock.localTime(out) && out.tm_year >= 125 && out.tm_year < 200) return true;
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
  if (!halClock.isAvailable()) return;
  static clockhandoff::Planner planner;
  const clockhandoff::NetworkTime network = trustedtime::latestNetworkTime();
  switch (planner.next(network.generation, static_cast<uint32_t>(millis()))) {
    case clockhandoff::Step::None:
      return;
    case clockhandoff::Step::WriteNetworkTime: {
      // Wi-Fi was on anyway: SNTP is the better clock, so correct the RTC chip from it.
      const int64_t epoch = clockhandoff::projectedEpoch(network, esp_timer_get_time());
      if (!halClock.setUtc(static_cast<time_t>(epoch))) return;  // logged; kept and retried next period
      planner.written(network.generation);
      trustedtime::resync(epoch);  // undoes an RTC resync that ran between the sync and this write
      return;
    }
    case clockhandoff::Step::ResyncFromRtc: {
      time_t rtcEpoch = 0;
      if (halClock.readUtc(rtcEpoch)) trustedtime::resync(static_cast<int64_t>(rtcEpoch));
      return;
    }
  }
#endif
}

}  // namespace wallclock
