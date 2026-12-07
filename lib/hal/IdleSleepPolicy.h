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
// Extension points: allowing more screens is Inputs::screenAllowed (ticket #80); longer sleeps and
// more wake sources raise Plan::ms and add Inputs fields (ticket #79). msToDeadline only ever
// shortens a slice, so a scheduled redraw or phase end is never slept through.
namespace idlesleep {

inline constexpr uint32_t kDownclockMs = 500;    // full speed -> lowered clock
inline constexpr uint32_t kLightSleepMs = 1000;  // 100 Hz polling -> light sleep
inline constexpr uint32_t kSliceMs = 50;         // one light-sleep timer slice
inline constexpr uint32_t kPollMs = 10;          // awake poll cadence
inline constexpr uint32_t kNoDeadline = UINT32_MAX;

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
  return {Action::Sleep, false, slice};
}

}  // namespace idlesleep
