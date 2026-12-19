#include "util/WallClock.h"

#include <Arduino.h>
#include <HalClock.h>
#include <I18n.h>
#include <TrustedTime.h>
#ifndef SIMULATOR
#include <esp_timer.h>  // syncSystemClock() only; the simulator has no ESP-IDF timer
#endif

#include <cstdint>
#include <cstdio>

#include "focus/FocusService.h"
#include "util/ClockText.h"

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
  if (size < 6u) return false;
  struct tm local{};
  if (!localNow(local)) return false;
  if (use12Hour) {
    return clocktext::format12Hour(buf, size, local.tm_hour, local.tm_min,
                                   local.tm_hour >= 12 ? tr(STR_CLOCK_PM) : tr(STR_CLOCK_AM));
  }
  snprintf(buf, size, "%02d:%02d", local.tm_hour, local.tm_min);
  return true;
}

void syncSystemClock() {
#ifndef SIMULATOR  // the simulator runs on the host clock
  if (!halClock.isAvailable()) return;
  struct HardwareClocks {
    static void setSystemClock(const int64_t epoch) { trustedtime::resync(epoch); }
    static bool writeRtc(const int64_t epoch) { return halClock.setUtc(static_cast<time_t>(epoch)); }  // logs a failure
    static bool readRtc(int64_t& epoch) {
      time_t utc = 0;
      if (!halClock.readUtc(utc)) return false;
      epoch = static_cast<int64_t>(utc);
      return true;
    }
  };
  static clockhandoff::Planner planner;
  HardwareClocks clocks;
  const clockhandoff::NetworkTime network = trustedtime::latestNetworkTime();
  clockhandoff::runPass(planner, network, static_cast<uint32_t>(millis()), esp_timer_get_time(), clocks);
#endif
}

}  // namespace wallclock
