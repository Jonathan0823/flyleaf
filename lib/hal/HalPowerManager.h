#pragma once

#include <Arduino.h>
#include <BatteryMonitor.h>
#include <InputManager.h>
#include <Logging.h>
#include <freertos/semphr.h>

#include <atomic>
#include <cassert>

#include "HalGPIO.h"

class HalPowerManager;
extern HalPowerManager powerManager;  // Singleton

class HalPowerManager {
  int normalFreq = 0;  // MHz
  bool isLowPower = false;

  mutable int _batteryCachedPercent = 0;         // Last read battery percentage (0-100)
  mutable unsigned long _batteryLastPollMs = 0;  // Timestamp of last battery read in milliseconds

  enum LockMode { None, NormalSpeed };
  LockMode currentLockMode = None;
  SemaphoreHandle_t modeMutex = nullptr;  // Protect access to currentLockMode
  std::atomic<uint8_t> lockWaiters{0};    // Locks being acquired: light sleep declines while any is

 public:
#if BOARD_HAS_PSRAM
  static constexpr int LOW_POWER_FREQ = 80;  // MHz
#else
  static constexpr int LOW_POWER_FREQ = 10;  // MHz
#endif
  static constexpr unsigned long IDLE_POWER_SAVING_MS = 3000;  // ms, idle tail when light sleep is not in use
  static constexpr unsigned long BATTERY_POLL_MS = 1500;       // ms

  void begin();

  // Control CPU frequency for power saving
  void setPowerSaving(bool enabled);

  // Setup wake up GPIO and enter deep sleep
  // Should be called inside main loop() to handle the currentLockMode
  // wakeOnHeldButton: arm the wake without waiting for the power button's
  // release, so a press that is still down wakes the device straight back up
  // through the normal power-button wake path.
  // extraWakePins: active-low lines that also wake deep sleep (Up/Down keys, an IMU
  // interrupt), armed with the power button; boards with an active-low power button only.
  void startDeepSleep(HalGPIO& gpio, bool wakeOnHeldButton = false, uint64_t extraWakePins = 0) const;

#if FREEINK_DEVICE_PICCO
  // While USB powers the device, light-sleep instead of deep sleep (deep sleep
  // cannot observe the charger), calling onStatus whenever the charging state
  // or percentage changes. Returns true when the power button ended the hold,
  // false when USB went away or was never present.
  bool holdWhileUsbPowered(HalGPIO& gpio, void (*onStatus)(bool charging, uint16_t percent)) const;
#endif

  enum class SleepEnd : uint8_t { Declined, Timer, Input };

  // Light-sleeps for ms; the power button, and on the Sticky touch INT, up and down, end it early. Declined
  // means it did not sleep (a Lock, Wi-Fi, USB, buzzer, blocked() or an active wake line); the caller polls.
  SleepEnd lightSleep(const HalGPIO& gpio, uint32_t ms, bool (*blocked)() = nullptr) const;
  // True when up and down can wake light sleep (Sticky); elsewhere only the power button can.
  bool navButtonsCanWake() const;
  // Up/down pins that can wake deep sleep alongside an active-low power button (ext1 any-low); 0 elsewhere.
  uint64_t navDeepSleepWakeMask() const;
  // True when touch and every button can wake light sleep on their own and none is active right now.
  bool inputWakeIdle(const HalGPIO& gpio) const;

  // Get battery percentage (range 0-100)
  uint16_t getBatteryPercentage() const;

  // RAII helper class to manage power saving locks
  // Usage: create an instance of Lock in a scope to disable power saving, for example when running a task that needs
  // full performance. When the Lock instance is destroyed (goes out of scope), power saving will be re-enabled.
  class Lock {
    friend class HalPowerManager;
    bool valid = false;

   public:
    explicit Lock();
    ~Lock();

    // Non-copyable and non-movable
    Lock(const Lock&) = delete;
    Lock& operator=(const Lock&) = delete;
    Lock(Lock&&) = delete;
    Lock& operator=(Lock&&) = delete;
  };
};
