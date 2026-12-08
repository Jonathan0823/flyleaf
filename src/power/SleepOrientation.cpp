#include "SleepOrientation.h"

#include "CrossPointSettings.h"
#include "SleepOrientationPolicy.h"

#ifdef SIMULATOR

namespace sleeporientation {
bool autoRotateSupported() { return false; }
void prepareForSleep(bool) {}
bool sleepScreenUpsideDown() {
  return preferredFacing(SETTINGS.sleepScreenOrientation, SETTINGS.orientation == CrossPointSettings::INVERTED) ==
         Facing::UpsideDown;
}
bool isCheckWake() { return false; }
bool facingChangedAfterWake() { return false; }
uint64_t wakePinsForSleep() { return 0; }
void redrawDone() {}
void rememberImage(const std::string&) {}
const char* rememberedImage() { return ""; }
}  // namespace sleeporientation

#else

#include <Arduino.h>
#include <BoardConfig.h>
#include <HalPowerManager.h>
#include <HalTiltSensor.h>
#include <Logging.h>
#include <esp_sleep.h>
#include <soc/soc_caps.h>

#include <cstring>

namespace sleeporientation {
namespace {

// The accelerometer axis along the portrait vertical, and its sign when the top edge points up, in the
// SDK's board frame (gyro X is the portrait left/right tilt axis, so accel X runs top to bottom).
// Pending hardware validation on a Sticky; readVertical() logs the raw gravity for it.
constexpr float UPRIGHT_SIGN = 1.0f;

// A key pressed to wake the device is usually still down when it goes back to sleep.
constexpr unsigned long KEY_RELEASE_WAIT_MS = 1000;

// "/.sleep/" plus the longest file name the custom image picker accepts (255 bytes and its terminator).
constexpr size_t IMAGE_PATH_LEN = 8 + 256;

struct State {
  uint8_t facing;      // Facing the panel shows
  uint8_t autoRotate;  // AutoRotate armed for this sleep; Off when the screen cannot be redrawn
  char image[IMAGE_PATH_LEN];
};
RTC_DATA_ATTR State state;

// A facing a check wake is redrawing to. It reaches state only once the redraw is done, so a failed boot
// leaves the old facing and the next check retries.
bool redrawPending = false;
Facing redrawFacing = Facing::Upright;

// Fresh-drawn sleep screens can be redrawn on a later boot. Transparent and Quick Resume draw over the
// frame left on the panel, which a wake loses.
bool canRedraw(const bool quickResume) {
  if (quickResume) return false;
  switch (SETTINGS.sleepScreen) {
    case CrossPointSettings::TRANSPARENT_CUSTOM:
    case CrossPointSettings::COVER_TRANSPARENT:
    case CrossPointSettings::QUICK_RESUME:
      return false;
    default:
      return true;
  }
}

bool readVertical(float& verticalG) {
  float ax = 0, ay = 0, az = 0;
  if (!halTiltSensor.readGravity(ax, ay, az)) return false;
  verticalG = ax * UPRIGHT_SIGN;
  LOG_INF("SLO", "Gravity x=%.2f y=%.2f z=%.2f g", ax, ay, az);
  return true;
}

uint64_t releasedPins(const uint64_t mask) {
  uint64_t released = 0;
  for (int pin = 0; pin < 64; ++pin) {
    if ((mask >> pin) & 1) {
      if (digitalRead(pin) == HIGH) released |= 1ULL << pin;
    }
  }
  return released;
}

}  // namespace

// A check wake sleeps again without starting the display, so the panel must lose power in deep sleep.
bool autoRotateSupported() {
  return halTiltSensor.hasAccelerometer() && BoardConfig::ACTIVE.display.powerEnable >= 0 &&
         powerManager.navDeepSleepWakeMask() != 0;
}

void prepareForSleep(const bool quickResume) {
  const Facing preferred =
      preferredFacing(SETTINGS.sleepScreenOrientation, SETTINGS.orientation == CrossPointSettings::INVERTED);
  const AutoRotate mode =
      autoRotateSupported() ? autoRotateFromSetting(SETTINGS.sleepScreenAutoRotate) : AutoRotate::Off;
  float verticalG = 0;
  const bool haveReading = mode != AutoRotate::Off && !quickResume && readVertical(verticalG);
  state.facing = static_cast<uint8_t>(facingForSleep(mode, preferred, haveReading, verticalG));
  state.autoRotate = static_cast<uint8_t>(canRedraw(quickResume) ? mode : AutoRotate::Off);
  state.image[0] = '\0';
  redrawPending = false;
  if (mode != AutoRotate::Off) {
    LOG_INF("SLO", "Sleep facing %s, checks %s", state.facing ? "upside down" : "upright",
            state.autoRotate ? "armed" : "off for this screen");
  }
}

bool sleepScreenUpsideDown() {
  const Facing shown = redrawPending ? redrawFacing : static_cast<Facing>(state.facing);
  return shown == Facing::UpsideDown;
}

bool isCheckWake() {
#if SOC_PM_SUPPORT_EXT1_WAKEUP
  if (state.autoRotate == static_cast<uint8_t>(AutoRotate::Off)) return false;
  if (esp_reset_reason() != ESP_RST_DEEPSLEEP || esp_sleep_get_wakeup_cause() != ESP_SLEEP_WAKEUP_EXT1) return false;
  const uint64_t woke = esp_sleep_get_ext1_wakeup_status();
  const int8_t power = BoardConfig::ACTIVE.input.power;
  return woke != 0 && power >= 0 && (woke & (1ULL << power)) == 0;
#else
  return false;
#endif
}

bool facingChangedAfterWake() {
  float verticalG = 0;
  if (!readVertical(verticalG)) return false;
  const auto current = static_cast<Facing>(state.facing);
  const Facing next = decideFacing(verticalG, current);
  if (next == current) return false;
  redrawFacing = next;
  redrawPending = true;
  LOG_INF("SLO", "Turned %s; redrawing the sleep screen", next == Facing::UpsideDown ? "upside down" : "upright");
  return true;
}

void redrawDone() {
  if (!redrawPending) return;
  state.facing = static_cast<uint8_t>(redrawFacing);
  redrawPending = false;
}

uint64_t wakePinsForSleep() {
  const auto mode = static_cast<AutoRotate>(state.autoRotate);
  if (mode == AutoRotate::Off) return 0;

  const uint64_t keys = powerManager.navDeepSleepWakeMask();
  for (int pin = 0; pin < 64; ++pin) {
    if ((keys >> pin) & 1) pinMode(pin, INPUT_PULLUP);
  }
  // A key still down would wake the chip straight back up; one held past the wait stays unarmed this sleep.
  const unsigned long start = millis();
  while (releasedPins(keys) != keys && millis() - start < KEY_RELEASE_WAIT_MS) delay(10);
  uint64_t mask = releasedPins(keys);
  if (mask != keys) LOG_ERR("SLO", "Up/Down held; leaving it unarmed for this sleep");

  if (mode == AutoRotate::Automatic) {
    const int8_t imuPin = halTiltSensor.orientationWakePin();
    if (imuPin >= 0 && halTiltSensor.armOrientationWake()) {
      pinMode(imuPin, INPUT_PULLUP);
      delay(1);
      if (digitalRead(imuPin) == LOW) {
        // A turn since arming latches the IMU's own interrupt; clear it before blaming the line.
        halTiltSensor.clearOrientationLatch();
        delay(1);
      }
      if (digitalRead(imuPin) == HIGH) {
        mask |= 1ULL << imuPin;
      } else {
        // The fuel gauge shares the line; a low level here would wake the chip in a loop.
        LOG_ERR("SLO", "IMU wake line held low; turning checks use the keys only");
        halTiltSensor.disarmOrientationWake();
        halTiltSensor.deepSleep();
      }
    }
  }
  return mask;
}

void rememberImage(const std::string& path) {
  if (path.size() >= IMAGE_PATH_LEN) {
    state.image[0] = '\0';
    return;
  }
  std::memcpy(state.image, path.c_str(), path.size() + 1);
}

const char* rememberedImage() {
  state.image[IMAGE_PATH_LEN - 1] = '\0';
  return state.image;
}

}  // namespace sleeporientation

#endif  // SIMULATOR
