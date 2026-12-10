#pragma once

#include <cstdint>
#include <string>

// Sleep screen orientation: the user's default, turned over by Up/Down while asleep (On Button Press), or
// set by the IMU at sleep and on wakes from its orientation interrupt (Automatic). On Button Press starts
// each sleep from the last facing shown, until the default facing or Auto-Rotate mode changes; Automatic
// uses it when the IMU reading is unclear or missing. The state
// lives in RTC memory, so it survives deep sleep but not a power loss or a flash.
namespace sleeporientation {

// True when this board can check its orientation while asleep: an IMU, and Up/Down keys that can wake
// deep sleep alongside an active-low power button.
bool autoRotateSupported();

// Before the sleep screen renders: picks its facing (reading the IMU in Automatic; an unclear reading keeps
// the last facing) and decides
// whether this sleep arms the orientation checks. quickResume: the sleep keeps the last page.
void prepareForSleep(bool quickResume);

// True when the sleep screen draws upside down.
bool sleepScreenUpsideDown();

// True when an Up/Down key or the IMU, not the power button, woke the chip from an armed sleep and the
// power button is not down now.
bool isCheckWake();

// True while the power button is down. A check wake that sees it turns the device on instead of sleeping.
bool powerButtonHeld();

// On a check wake: turns the facing over (On Button Press) or re-reads the IMU (Automatic). True when the
// facing changed and the sleep screen needs a redraw.
bool facingChangedAfterWake();

// After a check wake's redraw has reached the panel: records the new facing.
void redrawDone();

// The extra wake lines for the coming deep sleep, beyond the power button: Up/Down in On Button Press, the
// IMU interrupt in Automatic (Up/Down when it cannot be armed). Call last before
// HalPowerManager::startDeepSleep: it may wait briefly for Up/Down to release.
uint64_t wakePinsForSleep();

// The custom image on the sleep screen, so a redraw keeps it instead of picking another.
void rememberImage(const std::string& path);
const char* rememberedImage();

}  // namespace sleeporientation
