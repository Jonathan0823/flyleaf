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

}  // namespace

bool runIdleSleep(const unsigned long idleMs, const uint32_t msToAutoSleep, const bool holdsCpu) {
  idlesleep::Inputs in;
  in.idleMs = static_cast<uint32_t>(idleMs);
  in.longSleepScreen = activityManager.allowsLongIdleSleep();
  in.lockHeld = RenderLock::peek();
  in.wifiOn = WiFi.getMode() != WIFI_MODE_NULL;
  in.bleOn = bleBusy();
  in.usbPowered = gpio.isUsbConnectedCached();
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
      const auto end = powerManager.lightSleep(gpio, plan.ms, bleBusy);
      if (end == HalPowerManager::SleepEnd::Declined) {
        delay(idlesleep::kPollMs);
      } else {
        // An input wake returns without a delay so the first poll samples the press at once.
        wakeStats.record(plan.ms > idlesleep::kSliceMs, end == HalPowerManager::SleepEnd::Input);
      }
      return true;
    }
  }
  return false;
}

#endif  // SIMULATOR
