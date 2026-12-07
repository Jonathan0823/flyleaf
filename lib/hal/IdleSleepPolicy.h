#pragma once

#include <cstdint>

// Pure decision for the idle tail of the main loop, kept free of hardware so it can be unit tested
// (port of upstream crosspoint-reader#2525 plus Flyleaf's guards). The caller gathers the facts into
// Inputs and carries out the Plan; no sleeping or GPIO happens here.
//
// Two-stage backoff on a screen that allows it: full speed and 100 Hz polling for the first
// kDownclockMs, a lowered clock until kLightSleepMs, then light sleep in kSliceMs timer slices
// (input is polled after each slice, so latency stays one slice). Any guard that says the CPU must
// stay up hands the loop back to the pre-existing idle tail (Action::Legacy), so a screen or a state
// the policy does not cover behaves exactly as before.
//
// Long sleeps (ticket #79): when touch and the buttons can wake the CPU themselves (Inputs::wakeSourcesIdle)
// and tilt page turn is not polling the gyro, the sleep stretches to the next scheduled work instead of
// a 50 ms slice, and Plan::wakeOnInput asks the caller to arm those wake lines. Otherwise the slices stay.
//
// Extension points: allowing more screens is Inputs::screenAllowed (ticket #80). msToDeadline never
// lets a sleep run past the next scheduled work (minute redraw, phase end).
namespace idlesleep {

inline constexpr uint32_t kDownclockMs = 500;    // full speed -> lowered clock
inline constexpr uint32_t kLightSleepMs = 1000;  // 100 Hz polling -> light sleep
inline constexpr uint32_t kSliceMs = 50;         // one light-sleep timer slice
inline constexpr uint32_t kPollMs = 10;          // awake poll cadence
inline constexpr uint32_t kNoDeadline = UINT32_MAX;
inline constexpr uint32_t kMaxSleepMs = 30000;     // longest single sleep: bounds battery, deep-sleep timer checks
inline constexpr uint32_t kDeadlineGuardMs = 1000;  // the clock has 1 s resolution: wake this early, then slice

struct Inputs {
  uint32_t idleMs = 0;                  // time since the last user or background activity
  bool screenAllowed = false;           // the foreground screen allows idle light sleep
  bool lockHeld = false;                // a HalPowerManager::Lock (render in flight) is held
  bool wifiOn = false;                  // Wi-Fi mode is not off
  bool bleOn = false;                   // radio running, starting, stopping, scanning or linked
  bool usbPowered = false;              // upstream's USB guard (on the Sticky: charging)
  bool buzzerPlaying = false;           // LEDC stops in light sleep
  bool fingerDown = false;              // no sleep mid-gesture
  bool skipLoopDelay = false;           // the activity asked for a spinning loop
  bool preventAutoSleep = false;        // the activity has background work
  bool sdWritePending = false;          // a deferred record write still waits for the card
  bool exclusiveStorage = false;        // the host owns the SD card (USB Drive)
  bool holdsCpu = false;                // a radio host asked for full speed
  bool debouncePending = false;         // a button edge is mid-debounce: re-poll fast
  bool tiltActive = false;              // tilt page turn is on in the reader: the gyro is read after each slice
  bool wakeSourcesIdle = false;         // touch INT usable and touch, up, down and power all at rest
  uint32_t msToDeadline = kNoDeadline;  // time to the next scheduled work (minute redraw, phase end)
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
  bool wakeOnInput = false;  // Sleep only: arm touch INT and the buttons as wake lines
};

// Whether a sleep longer than kSliceMs is allowed (ticket #79). Tilt detection reads the gyro every
// kSliceMs, so a slice that long is the most it may sleep while tilt is active.
constexpr bool longSleepAllowed(const Inputs& in) { return !in.tiltActive; }

// True while any rule says the CPU must stay up. A running Pomodoro is deliberately not here: it only
// holds off deep sleep, never light sleep.
constexpr bool blocksSleep(const Inputs& in) {
  return in.lockHeld || in.wifiOn || in.bleOn || in.usbPowered || in.buzzerPlaying || in.fingerDown ||
         in.skipLoopDelay || in.preventAutoSleep || in.sdWritePending || in.exclusiveStorage || in.holdsCpu;
}

constexpr Plan plan(const Inputs& in) {
  if (!in.screenAllowed || blocksSleep(in)) return {Action::Legacy, false, 0};
  if (in.idleMs < kDownclockMs) return {Action::Poll, false, kPollMs};
  if (in.idleMs < kLightSleepMs) return {Action::Poll, true, kPollMs};
  if (in.debouncePending) return {Action::Poll, false, kPollMs};
  const uint32_t slice = in.msToDeadline < kSliceMs ? in.msToDeadline : kSliceMs;
  if (slice == 0) return {Action::Poll, false, kPollMs};
  if (longSleepAllowed(in) && in.wakeSourcesIdle) {
    uint32_t longMs = kMaxSleepMs;
    if (in.msToDeadline < kMaxSleepMs) {
      // Stop short of a real deadline by the clock's resolution; the final stretch runs in slices.
      longMs = in.msToDeadline > kDeadlineGuardMs ? in.msToDeadline - kDeadlineGuardMs : 0;
    }
    if (longMs > kSliceMs) return {Action::Sleep, false, longMs, true};
  }
  return {Action::Sleep, false, slice};
}

// Milliseconds to the next scheduled redraw or phase end, for Inputs::msToDeadline. The Home clock redraws
// when the wall minute turns; a running Pomodoro also when its displayed minutes (remaining, rounded up)
// change; the phase end cue is due at phaseEnd. Epoch seconds, so the result is a whole number of seconds.
// A minute edge that has only just passed reports one second (the slice stretch) so that the once-a-second
// redraw check catches it before the next long sleep starts. nowSec <= 0 (clock unset) has no schedule.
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

}  // namespace idlesleep
