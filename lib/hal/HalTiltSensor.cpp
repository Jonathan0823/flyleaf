#include "HalTiltSensor.h"

#include <BoardConfig.h>
#include <I2cBusLock.h>
#include <Logging.h>
#include <Wire.h>

HalTiltSensor halTiltSensor;  // Singleton instance

namespace {
// LSM6DS3TR-C registers for the 4D orientation interrupt (datasheet; ST AN5130).
constexpr uint8_t LSM_CTRL1_XL = 0x10;
constexpr uint8_t LSM_CTRL2_G = 0x11;
constexpr uint8_t LSM_CTRL3_C = 0x12;
constexpr uint8_t LSM_CTRL6_C = 0x15;
constexpr uint8_t LSM_CTRL8_XL = 0x17;
constexpr uint8_t LSM_D6D_SRC = 0x1D;  // reading it clears a latched orientation interrupt
constexpr uint8_t LSM_TAP_CFG = 0x58;
constexpr uint8_t LSM_TAP_THS_6D = 0x59;
constexpr uint8_t LSM_MD1_CFG = 0x5E;

constexpr uint8_t CTRL1_XL_26HZ_2G = 0x20;
constexpr uint8_t CTRL2_G_OFF = 0x00;
constexpr uint8_t CTRL3_C_INT_ACTIVE_LOW_OPEN_DRAIN = 0x30;  // H_LACTIVE | PP_OD
constexpr uint8_t CTRL6_C_XL_LOW_POWER = 0x10;               // XL_HM_MODE: low power at 26 Hz
constexpr uint8_t CTRL8_XL_LPF2_ON_6D = 0x01;
constexpr uint8_t TAP_CFG_INTERRUPTS_LATCHED = 0x81;  // INTERRUPTS_ENABLE | LIR
constexpr uint8_t TAP_THS_6D_4D_60DEG = 0xC0;         // D4D_EN (ignore face up/down), SIXD_THS = 60 degrees
constexpr uint8_t MD1_CFG_INT1_6D = 0x04;

// Sticky: INT1 is the 6D_INTn net to GPIO7, which the fuel gauge's BFG_INT shares; R61 is not fitted, so
// the line needs an open-drain driver and the ESP32's pull-up.
constexpr int8_t STICKY_IMU_INT_PIN = 7;

// Enough 26 Hz samples for the first position report to latch, so arming can clear it.
constexpr unsigned long ORIENTATION_SETTLE_MS = 150;
// LSM6DS3 accelerometer turn-on plus a few 104 Hz samples.
constexpr unsigned long GRAVITY_SETTLE_MS = 40;
constexpr int GRAVITY_SAMPLES = 4;

// Set while a sleep's orientation wake is armed, so boots without one skip the I2C disarm.
RTC_DATA_ATTR bool orientationWakeArmed = false;

TwoWire& sensorWire() {
#if SOC_I2C_NUM > 1
  return BoardConfig::ACTIVE.sensors.i2cBus == 1 ? Wire1 : Wire;
#else
  return Wire;
#endif
}
}  // namespace

bool HalTiltSensor::readGyro(float& gx, float& gy, float& gz) const {
  Imu::Sample sample;
  if (!_sdkImu.read(sample)) return false;
  gx = sample.gx;
  gy = sample.gy;
  gz = sample.gz;
  return true;
}

void HalTiltSensor::begin() {
  if (!_sdkImu.begin()) {
    LOG_ERR("GYR", "SDK IMU not found");
    return;
  }
  // A sleep that armed the orientation wake left the interrupt on; tilt polling does not use it.
  disarmOrientationWake();
  // begin() leaves the sensors sampling; stand them by until tilt page turn
  // actually wakes them, so a disabled IMU doesn't drain the battery.
  if (!_sdkImu.sleep()) {
    LOG_ERR("GYR", "IMU standby failed");
  }
  // Tilt detection reads the gyro; accelerometer-only parts (SC7A20H) can't drive it.
  _available = _sdkImu.hasGyroscope();
  if (!_available) {
    LOG_INF("GYR", "IMU has no gyroscope");
    return;
  }
  _initMs = millis();
  _lastPollMs = millis();
  LOG_INF("GYR", "SDK IMU initialized");
}

bool HalTiltSensor::writeImuReg(const uint8_t reg, const uint8_t value) const {
  const freeink::I2cBusLock busLock;
  auto& wire = sensorWire();
  wire.beginTransmission(BoardConfig::ACTIVE.sensors.imuAddr);
  wire.write(reg);
  wire.write(value);
  return wire.endTransmission() == 0;
}

bool HalTiltSensor::readImuReg(const uint8_t reg, uint8_t& value) const {
  const freeink::I2cBusLock busLock;
  auto& wire = sensorWire();
  const uint8_t addr = BoardConfig::ACTIVE.sensors.imuAddr;
  wire.beginTransmission(addr);
  wire.write(reg);
  if (wire.endTransmission(false) != 0) return false;
  if (wire.requestFrom(addr, static_cast<uint8_t>(1), static_cast<uint8_t>(true)) < 1) return false;
  value = wire.read();
  return true;
}

bool HalTiltSensor::updateImuReg(const uint8_t reg, const uint8_t set, const uint8_t clear) const {
  uint8_t value = 0;
  if (!readImuReg(reg, value)) return false;
  return writeImuReg(reg, static_cast<uint8_t>((value & ~clear) | set));
}

bool HalTiltSensor::readGravity(float& ax, float& ay, float& az) {
  if (!_sdkImu.present()) return false;
  const bool wasAwake = _isAwake;
  if (!wasAwake) {
    if (!_sdkImu.wake()) {
      LOG_ERR("GYR", "IMU wake for gravity failed");
      return false;
    }
    delay(GRAVITY_SETTLE_MS);
  }
  float sx = 0, sy = 0, sz = 0;
  int count = 0;
  for (int attempt = 0; attempt < GRAVITY_SAMPLES * 3 && count < GRAVITY_SAMPLES; ++attempt) {
    Imu::Sample sample;
    if (_sdkImu.read(sample)) {
      sx += sample.ax;
      sy += sample.ay;
      sz += sample.az;
      ++count;
    }
    delay(10);
  }
  if (!wasAwake && !_sdkImu.sleep()) LOG_ERR("GYR", "IMU standby after gravity read failed");
  if (count == 0) {
    LOG_ERR("GYR", "No accelerometer samples");
    return false;
  }
  ax = sx / count;
  ay = sy / count;
  az = sz / count;
  return true;
}

int8_t HalTiltSensor::orientationWakePin() const {
  // TODO: move the IMU interrupt pin into the SDK board profile.
  if (BoardConfig::isSticky() && BoardConfig::ACTIVE.sensors.imuType == BoardConfig::ImuType::Lsm6ds3) {
    return STICKY_IMU_INT_PIN;
  }
  return -1;
}

bool HalTiltSensor::armOrientationWake() {
  if (!_sdkImu.present() || orientationWakePin() < 0) return false;
  orientationWakeArmed = true;  // before the first write, so a partial setup is still undone
  const bool ok = writeImuReg(LSM_CTRL2_G, CTRL2_G_OFF) && writeImuReg(LSM_CTRL1_XL, CTRL1_XL_26HZ_2G) &&
                  updateImuReg(LSM_CTRL6_C, CTRL6_C_XL_LOW_POWER, 0) &&
                  updateImuReg(LSM_CTRL8_XL, CTRL8_XL_LPF2_ON_6D, 0) &&
                  writeImuReg(LSM_TAP_THS_6D, TAP_THS_6D_4D_60DEG) &&
                  updateImuReg(LSM_CTRL3_C, CTRL3_C_INT_ACTIVE_LOW_OPEN_DRAIN, 0) &&
                  writeImuReg(LSM_TAP_CFG, TAP_CFG_INTERRUPTS_LATCHED) && writeImuReg(LSM_MD1_CFG, MD1_CFG_INT1_6D);
  if (!ok) {
    LOG_ERR("GYR", "Orientation interrupt setup failed");
    disarmOrientationWake();
    _sdkImu.sleep();
    return false;
  }
  delay(ORIENTATION_SETTLE_MS);
  clearOrientationLatch();
  _isAwake = false;  // sampling for the interrupt only; update() must wake() it again before tilt polling
  return true;
}

void HalTiltSensor::clearOrientationLatch() const {
  uint8_t src = 0;
  if (!readImuReg(LSM_D6D_SRC, src)) LOG_ERR("GYR", "Orientation latch read failed");
}

void HalTiltSensor::disarmOrientationWake() {
  if (!orientationWakeArmed || !_sdkImu.present() || orientationWakePin() < 0) return;
  uint8_t src = 0;
  const bool ok = writeImuReg(LSM_MD1_CFG, 0) && writeImuReg(LSM_TAP_CFG, 0) &&
                  updateImuReg(LSM_CTRL3_C, 0, CTRL3_C_INT_ACTIVE_LOW_OPEN_DRAIN) &&
                  updateImuReg(LSM_CTRL6_C, 0, CTRL6_C_XL_LOW_POWER) &&
                  updateImuReg(LSM_CTRL8_XL, 0, CTRL8_XL_LPF2_ON_6D) && readImuReg(LSM_D6D_SRC, src);
  if (ok) {
    orientationWakeArmed = false;
  } else {
    LOG_ERR("GYR", "Orientation interrupt clear failed; retrying next time");
  }
}

bool HalTiltSensor::wake() {
  if (!_available) {
    return false;
  }

  if (!_sdkImu.wake()) {
    LOG_ERR("GYR", "IMU wake failed");
    return false;
  }

  _lastPollMs = millis();
  _lastTiltMs = millis();
  _wakeMs = millis();
  _isAwake = true;
  return true;
}

bool HalTiltSensor::deepSleep() {
  if (!_available) {
    return false;
  }

  if (!_sdkImu.sleep()) {
    LOG_ERR("GYR", "IMU sleep failed");
    return false;
  }

  clearPendingEvents();
  _inTilt = false;
  _isAwake = false;
  return true;
}

void HalTiltSensor::update(const uint8_t mode, const uint8_t orientation, const bool inReader) {
  if (!_available) {
    return;
  }

  // State machine: wake up or sleep based on the enabled flag
  if ((mode != CrossPointTiltPageTurn::TILT_OFF) && !_isAwake) {
    _isAwake = wake();
    return;
  } else if ((mode == CrossPointTiltPageTurn::TILT_OFF) && _isAwake) {
    _isAwake = !deepSleep();
    return;
  }

  // If disabled, skip the rest of the polling logic and avoid unnecessary I2C traffic in non-reader activities
  if (!isPolling(mode, inReader)) {
    return;
  }

  const unsigned long now = millis();
  // Stabilization: discard readings during gyro startup transient
  if ((now - _wakeMs) < WAKE_STABILIZE_MS) {
    return;
  }

  if ((now - _lastPollMs) < POLL_INTERVAL_MS) {
    return;
  }
  _lastPollMs = now;

  float gx, gy, gz;
  if (!readGyro(gx, gy, gz)) {
    return;
  }

  // Map the gyro axis to left/right tilt based on reader orientation.
  // On the X3 PCB: X axis = left/right in portrait, Y axis = left/right in landscape.
  float tiltAxis;
  switch (orientation) {
    case CrossPointOrientation::PORTRAIT:
      tiltAxis = mode == CrossPointTiltPageTurn::TILT_INVERTED ? -gx : gx;
      break;
    case CrossPointOrientation::INVERTED:
      tiltAxis = mode == CrossPointTiltPageTurn::TILT_INVERTED ? gx : -gx;
      break;
    case CrossPointOrientation::LANDSCAPE_CW:
      tiltAxis = mode == CrossPointTiltPageTurn::TILT_INVERTED ? gy : -gy;
      break;
    case CrossPointOrientation::LANDSCAPE_CCW:
      tiltAxis = mode == CrossPointTiltPageTurn::TILT_INVERTED ? -gy : gy;
      break;
    default:
      tiltAxis = gx;
      break;
  }

  if (_inTilt) {
    // Wait for device to return to neutral before allowing next trigger
    if (fabsf(tiltAxis) < NEUTRAL_RATE_DPS) {
      _inTilt = false;
    }
  } else {
    // Check for new tilt gesture (with cooldown)
    if ((now - _lastTiltMs) >= COOLDOWN_MS) {
      if (tiltAxis > RATE_THRESHOLD_DPS) {
        _tiltForwardEvent = true;
        _hadActivity = true;
        _inTilt = true;
        _lastTiltMs = now;
        LOG_INF("GYR", "Forward Trigger=(%.1f) dps", tiltAxis);
      } else if (tiltAxis < -RATE_THRESHOLD_DPS) {
        _tiltBackEvent = true;
        _hadActivity = true;
        _inTilt = true;
        _lastTiltMs = now;
        LOG_INF("GYR", "Backward Trigger=(%.1f) dps", tiltAxis);
      }
    }
  }
}

bool HalTiltSensor::wasTiltedForward() {
  const bool val = _tiltForwardEvent;
  _tiltForwardEvent = false;
  return val;
}

bool HalTiltSensor::wasTiltedBack() {
  const bool val = _tiltBackEvent;
  _tiltBackEvent = false;
  return val;
}

bool HalTiltSensor::hadActivity() {
  const bool val = _hadActivity;
  _hadActivity = false;
  return val;
}

void HalTiltSensor::clearPendingEvents() {
  _tiltForwardEvent = false;
  _tiltBackEvent = false;
  _hadActivity = false;
  // Intentionally preserve _inTilt so a held tilt doesn't retrigger on next poll
}
