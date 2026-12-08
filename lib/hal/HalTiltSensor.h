#pragma once

#include <Arduino.h>
#include <Imu.h>

// TODO: Move enums into new header and share with CrossPointSettings.h
namespace CrossPointOrientation {
enum Value : uint8_t { PORTRAIT = 0, LANDSCAPE_CW = 1, INVERTED = 2, LANDSCAPE_CCW = 3 };
}

namespace CrossPointTiltPageTurn {
enum Value : uint8_t { TILT_OFF = 0, TILT_NORMAL = 1, TILT_INVERTED = 2 };
}

class HalTiltSensor;
extern HalTiltSensor halTiltSensor;  // Singleton

class HalTiltSensor {
  bool _available = false;
  mutable Imu _sdkImu;

  // Tilt gesture state machine
  bool _tiltForwardEvent = false;  // Consumed by wasTiltedForward()
  bool _tiltBackEvent = false;     // Consumed by wasTiltedBack()
  bool _hadActivity = false;       // Non-consuming flag for sleep timer
  bool _inTilt = false;            // Currently tilted past threshold
  bool _isAwake = false;           // Tracks power state
  unsigned long _initMs = 0;       // Timestamp of sensor init
  unsigned long _lastTiltMs = 0;   // Debounce / cooldown
  unsigned long _wakeMs = 0;       // Timestamp of last wake() for stabilization

  // Tuning constants
  static constexpr float RATE_THRESHOLD_DPS = 270.0f;      // Deg/sec speed to trigger flick
  static constexpr float NEUTRAL_RATE_DPS = 50.0f;         // Must stop moving below this rate before next trigger
  static constexpr unsigned long COOLDOWN_MS = 600;        // Minimum ms between triggers
  static constexpr unsigned long POLL_INTERVAL_MS = 50;    // 20 Hz polling
  static constexpr unsigned long WAKE_STABILIZE_MS = 300;  // Ignore readings after wake

  mutable unsigned long _lastPollMs = 0;

  bool readGyro(float& gx, float& gy, float& gz) const;
  bool writeImuReg(uint8_t reg, uint8_t value) const;
  bool readImuReg(uint8_t reg, uint8_t& value) const;
  bool updateImuReg(uint8_t reg, uint8_t set, uint8_t clear) const;

 public:
  // Call after BoardConfig has selected the active device.
  void begin();

  // Enables tilt polling state
  bool wake();

  // Puts tilt polling state to sleep
  bool deepSleep();

  // True if an IMU with a gyroscope is present (tilt page turn needs it)
  bool isAvailable() const { return _available; }

  // True if any IMU answered, accelerometer-only parts included
  bool hasAccelerometer() const { return _sdkImu.present(); }

  // Averages a few accelerometer samples (g, board frame), waking the IMU briefly if it is in standby.
  bool readGravity(float& ax, float& ay, float& az);

  // The GPIO the IMU's orientation interrupt reaches, or -1 when it is not wired to the ESP32.
  int8_t orientationWakePin() const;

  // Leaves the accelerometer sampling in low power with an orientation-change interrupt on
  // orientationWakePin(), active low and latched, for deep-sleep wake. False when unsupported.
  bool armOrientationWake();

  // Reads the orientation source register, releasing a latched interrupt.
  void clearOrientationLatch() const;

  // Clears the orientation interrupt and its latch, and restores the normal sampling mode.
  void disarmOrientationWake();

  // True while update() reads the gyro: an IMU with a gyroscope, tilt page turn on, and the reader open.
  bool isPolling(const uint8_t mode, const bool inReader) const {
    return _available && mode != CrossPointTiltPageTurn::TILT_OFF && inReader;
  }

  // Poll the accelerometer and update tilt gesture state.
  void update(const uint8_t mode, const uint8_t orientation, const bool inReader);

  // Returns true once per tilt-forward gesture (next page direction).
  // Consumed on read — subsequent calls return false until next gesture.
  bool wasTiltedForward();

  // Returns true once per tilt-back gesture (previous page direction).
  // Consumed on read.
  bool wasTiltedBack();

  // Non-consuming: true if any tilt activity occurred since last call.
  // Used to reset the auto-sleep inactivity timer.
  bool hadActivity();

  // Discard any pending tilt events (call when leaving reader or disabling tilt).
  void clearPendingEvents();
};
