#pragma once

#include <cstdint>

#include "FocusSession.h"

// Firmware-wide owner of the one focus session. Ticked from the main loop so
// the session keeps running when the Pomodoro screen is closed. All time comes
// from the trusted UTC clock; commands that need a clock fail while it is unset.
class FocusService {
 public:
  static FocusService& getInstance() { return instance; }

  // Main loop hook: advances a running session at most once per second.
  void tick();

  // True only while a phase is Running (paused, idle and ended sessions let the device sleep).
  bool preventAutoSleep() const { return focus.isRunning(); }

  const FocusSession& session() const { return focus; }
  // Bumped on every state change so screens know when to redraw.
  uint32_t revision() const { return changeCount; }
  // Trusted UTC epoch seconds, 0 when the clock is not set.
  static int64_t now();

  bool startWork();
  bool startNext();
  void pause();
  void resume();
  // Ends the current phase now; a skip never plays the cue.
  void skip();
  void stop();

  // Loads the saved record from the SD card and advances it to now. Call once at
  // boot (deep-sleep wake is a reset) after storage and the trusted clock are up.
  // A missing, corrupt or unknown-version record leaves the session Idle.
  void restore();

 private:
  static FocusService instance;

  FocusSession focus;
  uint32_t changeCount = 0;
  unsigned long lastTickMs = 0;

  // Called after every state change (never per tick) so the session survives restarts.
  void changed();
  void persist() const;
};

#define FOCUS FocusService::getInstance()
