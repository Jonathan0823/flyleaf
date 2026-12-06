#pragma once

#include <cstdint>

#include "FocusSession.h"
#include "PomodoroSettings.h"

// Firmware-wide owner of the one focus session. Ticked from the main loop so
// the session keeps running when the Pomodoro screen is closed. All time comes
// from the trusted UTC clock; commands that need a clock fail while it is unset.
class FocusService {
 public:
  static FocusService& getInstance() { return instance; }

  // Main loop hook: advances a running session at most once per second. With
  // storageUsable false (SD card detached) the record write is deferred to the
  // first tick that has storage again; the buzzer cue still plays.
  void tick(bool storageUsable = true);

  // True only while a phase is Running (paused, idle and ended sessions let the device sleep).
  // An unset clock cannot advance the session, so it never holds the device awake.
  bool preventAutoSleep() const { return focus.isRunning() && now() != 0; }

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

  // Plays the work-end cue at the saved repeat count so the user hears the
  // choice; silent while sound is off.
  void previewCue() const;
  // Silences a playing cue early (any button press, tap or remote action does this).
  static void stopCue();

  const PomodoroSettings& settings() const { return pomodoroSettings; }
  // Clamps, saves to the Flyleaf settings file and applies the lengths to phases
  // started afterwards; a running or paused phase keeps the length it began with.
  void updateSettings(const PomodoroSettings& next);

 private:
  static FocusService instance;

  FocusSession focus;
  PomodoroSettings pomodoroSettings;
  uint32_t changeCount = 0;
  unsigned long lastTickMs = 0;
  bool persistPending = false;
  unsigned long lastPersistRetryMs = 0;

  // Called after every state change (never per tick) so the session survives restarts.
  void changed();
  void changedDeferred();
  void persist();
  void markPending();
  void loadSettings();
  void saveSettings() const;
};

#define FOCUS FocusService::getInstance()
