#pragma once

#include <cstdint>

// Pure decision for the idle tail of the main loop: the caller gathers the facts into Inputs and
// carries out the Plan. Idle time steps from full speed to a lowered clock to light sleep.
namespace idlesleep {

inline constexpr uint32_t kDownclockMs = 500;    // full speed -> lowered clock
inline constexpr uint32_t kLightSleepMs = 1000;  // 100 Hz polling -> light sleep
inline constexpr uint32_t kSliceMs = 50;         // one short light-sleep slice
inline constexpr uint32_t kPollMs = 10;          // awake poll cadence
inline constexpr uint32_t kNoDeadline = UINT32_MAX;
inline constexpr uint32_t kStatusPollMs = 1500;     // longest sleep: USB and battery state are re-read this often
inline constexpr uint32_t kDeadlineGuardMs = 1000;  // the clock has 1 s resolution: wake this early, then slice

struct Inputs {
  uint32_t idleMs = 0;                   // time since the last user or background activity
  bool longSleepScreen = false;          // the screen keeps no millis() timers a long sleep would delay
  bool lockHeld = false;                 // a HalPowerManager::Lock (render in flight) is held
  bool wifiOn = false;                   // Wi-Fi mode is not off
  bool bleOn = false;                    // radio running, starting, stopping, scanning or linked
  bool usbPowered = false;               // charging: the CPU stays up
  bool buzzerPlaying = false;            // LEDC stops in light sleep
  bool fingerDown = false;               // no sleep mid-gesture
  bool skipLoopDelay = false;            // the activity asked for a spinning loop
  bool preventAutoSleep = false;         // the activity has background work
  bool sdWritePending = false;           // a deferred record write still waits for the card
  bool exclusiveStorage = false;         // the host owns the SD card (USB Drive)
  bool holdsCpu = false;                 // a radio host asked for full speed
  bool debouncePending = false;          // a button edge is mid-debounce: re-poll fast
  bool tiltActive = false;               // tilt page turn reads the gyro every slice
  bool navCannotWake = false;            // up or down cannot wake light sleep: keep raw polling
  bool wakeSourcesIdle = false;          // touch INT usable and touch, up, down and power all at rest
  uint32_t msToDeadline = kNoDeadline;   // time to the next scheduled redraw or phase end
  uint32_t msToAutoSleep = kNoDeadline;  // time to the deep-sleep timeout, kNoDeadline when it is off
};

enum class Action : uint8_t {
  Legacy,  // run the pre-existing idle tail unchanged
  Poll,    // delay(ms) at the clock the plan asks for
  Sleep,   // light sleep for ms; if the sleep is declined, Poll for kPollMs
};

struct Plan {
  Action action = Action::Legacy;
  bool lowPower = false;  // lowered CPU clock for the wait
  uint32_t ms = 0;
};

// True while any rule says the CPU must stay up. A running Pomodoro is deliberately not here: it only
// holds off deep sleep, never light sleep.
constexpr bool blocksSleep(const Inputs& in) {
  return in.lockHeld || in.wifiOn || in.bleOn || in.usbPowered || in.buzzerPlaying || in.fingerDown ||
         in.skipLoopDelay || in.navCannotWake || in.preventAutoSleep || in.sdWritePending || in.exclusiveStorage ||
         in.holdsCpu;
}

// A sleep longer than a slice needs a screen that opts in, every wake line armable and at rest, and no
// tilt polling (the gyro is read after each slice).
constexpr bool longSleepAllowed(const Inputs& in) { return in.longSleepScreen && in.wakeSourcesIdle && !in.tiltActive; }

// Length of a long sleep: capped by the status poll interval, the deep-sleep timeout and, one clock
// tick early, the next redraw.
constexpr uint32_t longSleepMs(const Inputs& in) {
  uint32_t ms = kStatusPollMs;
  if (in.msToAutoSleep < ms) ms = in.msToAutoSleep;
  if (in.msToDeadline < kNoDeadline) {
    const uint32_t untilRedraw = in.msToDeadline > kDeadlineGuardMs ? in.msToDeadline - kDeadlineGuardMs : 0;
    if (untilRedraw < ms) ms = untilRedraw;
  }
  return ms;
}

constexpr Plan plan(const Inputs& in) {
  if (blocksSleep(in)) return {Action::Legacy, false, 0};
  if (in.idleMs < kDownclockMs) return {Action::Poll, false, kPollMs};
  if (in.idleMs < kLightSleepMs) return {Action::Poll, true, kPollMs};
  if (in.debouncePending) return {Action::Poll, false, kPollMs};
  uint32_t slice = kSliceMs;
  if (in.msToDeadline < slice) slice = in.msToDeadline;
  if (in.msToAutoSleep < slice) slice = in.msToAutoSleep;
  if (slice == 0) return {Action::Poll, false, kPollMs};
  if (longSleepAllowed(in)) {
    const uint32_t ms = longSleepMs(in);
    if (ms > kSliceMs) return {Action::Sleep, false, ms};
  }
  return {Action::Sleep, false, slice};
}

// Milliseconds to the next scheduled redraw or phase end, whole seconds from epoch seconds. A minute
// edge that has only just passed reports one second so the loop keeps slicing across it. nowSec <= 0
// (clock unset) has no schedule.
constexpr uint32_t msToNextDeadline(int64_t nowSec, bool pomodoroRunning, int64_t phaseEndSec) {
  if (nowSec <= 0) return kNoDeadline;
  // 59 and 60 s to an edge mean it has only just passed: report 1 s, which keeps the loop slicing.
  const auto untilEdge = [](int64_t secs) { return secs >= 59 ? int64_t{1} : secs; };
  int64_t secs = untilEdge(60 - nowSec % 60);  // next wall minute
  if (pomodoroRunning) {
    const int64_t remaining = phaseEndSec - nowSec;
    if (remaining <= 0) return 0;
    const int64_t displayEdge = untilEdge((remaining - 1) % 60 + 1);  // ceil(remaining / 60) drops
    if (displayEdge < secs) secs = displayEdge;
    if (remaining < secs) secs = remaining;
  }
  return static_cast<uint32_t>(secs) * 1000u;
}

// Milliseconds until the deep-sleep timeout, kNoDeadline when it is disabled (timeoutMs 0), 0 when due.
constexpr uint32_t msToAutoSleep(uint32_t timeoutMs, uint32_t idleMs) {
  if (timeoutMs == 0) return kNoDeadline;
  return idleMs >= timeoutMs ? 0 : timeoutMs - idleMs;
}

}  // namespace idlesleep
