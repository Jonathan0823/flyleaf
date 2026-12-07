#include "power/IdleSleep.h"

#ifdef SIMULATOR
// The simulator has no light sleep: the legacy idle tail runs.
bool runIdleSleep(unsigned long, uint32_t, bool) { return false; }
#else

#include <BlePageTurner.h>
#include <HalBuzzer.h>
#include <HalGPIO.h>
#include <HalPowerManager.h>
#include <HalTiltSensor.h>
#include <IdleSleepPolicy.h>
#include <Logging.h>
#include <WiFi.h>

#include "CrossPointSettings.h"
#include "activities/ActivityManager.h"
#include "activities/RenderLock.h"
#include "focus/FocusService.h"

#include <string_view>

static_assert(idlesleep::kStatusPollMs <= HalPowerManager::BATTERY_POLL_MS,
              "a long sleep must not outlast the battery poll interval");

namespace {

constexpr unsigned long STATS_PERIOD_MS = 60000;

bool bleBusy() {
  const auto ble = bleturner::status();
  return ble.running || ble.stopping || ble.starting || ble.scanning || ble.connected || ble.connecting;
}

// Wakes in the current minute, logged once a minute so wakes per minute can be read at the normal LOG_LEVEL.
struct WakeStats {
  unsigned long windowStart = 0;
  unsigned long slices = 0;
  unsigned long longSleeps = 0;
  unsigned long inputWakes = 0;

  void record(const bool longSleep, const bool byInput) {
    (longSleep ? longSleeps : slices)++;
    if (byInput) inputWakes++;
    const unsigned long now = millis();
    if (now - windowStart < STATS_PERIOD_MS) return;
    LOG_INF("IDL", "Last minute: %lu slices, %lu long sleeps, %lu input wakes", slices, longSleeps, inputWakes);
    windowStart = now;
    slices = longSleeps = inputWakes = 0;
  }
};

WakeStats wakeStats;

// TEMPORARY battery-test aid, only in rc and dev builds: totals from the moment USB is unplugged, printed once a
// minute after it is plugged back in, since light sleep never runs on USB and the serial log needs the cable.
// Delete once the rc battery runs are done.
constexpr bool kRcBuild = std::string_view(FLYLEAF_VERSION).find("-rc") != std::string_view::npos;
constexpr bool kBatteryStats = LOG_LEVEL >= 2 || kRcBuild;

struct BatteryStats {
  bool onBattery = false;
  bool haveRun = false;
  unsigned long startMs = 0;
  unsigned long endMs = 0;
  unsigned long lastPrintMs = 0;
  unsigned long asleepMs = 0;
  unsigned long slices = 0;
  unsigned long longSleeps = 0;
  unsigned long inputWakes = 0;

  void observe(const bool usbPowered, const unsigned long now) {
    if (!usbPowered && !onBattery) {
      *this = BatteryStats{};
      onBattery = true;
      startMs = now;
    } else if (usbPowered && onBattery) {
      onBattery = false;
      haveRun = true;
      endMs = now;
      print(now);
    } else if (usbPowered && haveRun && now - lastPrintMs >= STATS_PERIOD_MS) {
      print(now);
    }
  }

  void record(const unsigned long sleptMs, const bool longSleep, const bool byInput) {
    if (!onBattery) return;
    asleepMs += sleptMs;
    (longSleep ? longSleeps : slices)++;
    if (byInput) inputWakes++;
  }

  void print(const unsigned long now) {
    lastPrintMs = now;
    const unsigned long runMs = endMs - startMs;
    const unsigned long asleepPct = runMs > 0 ? static_cast<unsigned long>(100ULL * asleepMs / runMs) : 0;
    LOG_INF("IDL", "Since unplug: %lu min on battery, ~%lu%% asleep, %lu long sleeps, %lu slices, %lu input wakes",
            runMs / 60000, asleepPct, longSleeps, slices, inputWakes);
  }
};

BatteryStats batteryStats;

}  // namespace

bool runIdleSleep(const unsigned long idleMs, const uint32_t msToAutoSleep, const bool holdsCpu) {
  idlesleep::Inputs in;
  in.idleMs = static_cast<uint32_t>(idleMs);
  in.longSleepScreen = activityManager.allowsLongIdleSleep();
  in.lockHeld = RenderLock::peek();
  in.wifiOn = WiFi.getMode() != WIFI_MODE_NULL;
  in.bleOn = bleBusy();
  in.usbPowered = gpio.isUsbConnectedCached();
  if (kBatteryStats) batteryStats.observe(in.usbPowered, millis());
  in.buzzerPlaying = HAL_BUZZER.isPlaying();
  in.fingerDown = gpio.isFingerDown();
  // skipLoopDelay stays false: main only gets here when the hint it read under RenderLock was off.
  in.preventAutoSleep = activityManager.preventAutoSleep();  // not FOCUS: a Pomodoro only holds off deep sleep
  in.sdWritePending = FOCUS.writePending();                  // settings and progress saves are synchronous
  in.exclusiveStorage = activityManager.requiresExclusiveStorageLoop();
  in.holdsCpu = holdsCpu;
  in.debouncePending = gpio.isDebouncePending();
  in.tiltActive = halTiltSensor.isPolling(SETTINGS.tiltPageTurn, activityManager.isReaderActivity());
  in.wakeSourcesIdle = powerManager.inputWakeIdle(gpio);
  in.navCannotWake = !powerManager.navButtonsCanWake();
  in.msToDeadline =
      idlesleep::msToNextDeadline(FocusService::now(), FOCUS.session().isRunning(), FOCUS.session().endTime());
  in.msToAutoSleep = msToAutoSleep;

  const idlesleep::Plan plan = idlesleep::plan(in);
  switch (plan.action) {
    case idlesleep::Action::Legacy:
      return false;
    case idlesleep::Action::Poll:
      powerManager.setPowerSaving(plan.lowPower);
      delay(plan.ms);
      return true;
    case idlesleep::Action::Sleep: {
      powerManager.setPowerSaving(false);  // race to sleep at the normal clock
      const unsigned long sleepStart = millis();
      const auto end = powerManager.lightSleep(gpio, plan.ms, bleBusy);
      if (end == HalPowerManager::SleepEnd::Declined) {
        delay(idlesleep::kPollMs);
      } else {
        // An input wake returns without a delay so the first poll samples the press at once.
        const bool longSleep = plan.ms > idlesleep::kSliceMs;
        const bool byInput = end == HalPowerManager::SleepEnd::Input;
        wakeStats.record(longSleep, byInput);
        if (kBatteryStats) batteryStats.record(millis() - sleepStart, longSleep, byInput);
      }
      return true;
    }
  }
  return false;
}

#endif  // SIMULATOR
