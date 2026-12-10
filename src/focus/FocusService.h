#pragma once

#include <cstdint>
#include <string>
#include <string_view>

#include "FocusLog.h"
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
  // first tick that has storage again (the Focus Session end record too); the buzzer cue still plays.
  void tick(bool storageUsable = true);

  // True only while a phase is Running (paused, idle and ended sessions let the device sleep).
  // An unset clock cannot advance the session, so it never holds the device awake.
  bool preventAutoSleep() const { return focus.isRunning() && now() != 0; }
  // A record, settings or work-end write is still waiting for the card; the device must not light-sleep on it.
  bool writePending() const { return persistPending || endPending || settingsPending; }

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

  // --- Intent and Outcome (#60) ---
  // Optional: set before a work phase starts (one-tap start works without it). The Intent is used by the
  // next work phase that starts and then cleared. `taskId` is a Task id when the Intent is a picked Task.
  void setIntent(std::string_view text, std::string_view taskId);
  void clearIntent();
  // True when a work phase can start next (Idle, or waiting after a break).
  bool canSetIntent() const;
  // The Intent to show: the one of the work phase in progress or just ended, else the one set for the next.
  const std::string& shownIntent() const;
  // True from the end of a work phase until the Outcome is answered or the next phase starts.
  bool outcomePending() const { return awaitingOutcome; }
  // The Task picked as the Intent of the Session waiting for its Outcome ("" when none).
  const std::string& outcomeTaskId() const { return openTaskId; }
  // Saves the Outcome (Done, Partly or NotDone) and closes the Session. Never touches the Task.
  // False when the write failed: the Outcome stays pending and can be answered again.
  bool answerOutcome(focuslog::Outcome outcome);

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
  // Intent for the next work phase, and the Intent of the Session in progress or waiting for its Outcome.
  std::string nextIntent;
  std::string nextTaskId;
  std::string openIntent;
  std::string openTaskId;
  bool awaitingOutcome = false;
  bool sessionOpen = false;  // a Focus Session line is open in the log
  int64_t openStart = 0;     // start of that Session (for the Linked Habit check), kept so no file is read
  // A work phase end that could not be saved (storage detached for the USB handoff, or a failed write): waits here.
  bool endPending = false;
  int64_t pendingEndedAt = 0;
  bool pendingCompleted = false;
  unsigned long lastEndRetryMs = 0;
  unsigned long lastPersistRetryMs = 0;
  // The Pomodoro settings file could not be written: tick() retries it.
  bool settingsPending = false;
  unsigned long lastSettingsRetryMs = 0;

  // Called after every state change (never per tick) so the session survives restarts.
  void changed();
  void changedDeferred();
  void persist();
  void markPending();
  void loadSettings();
  void saveSettings();
  // Focus Session log: failures only log, the timer never depends on them.
  void logWorkStarted(int64_t epoch);
  void logWorkEnded(int64_t endedAt, bool completed);
  void logStopped(int64_t epoch);
  void restoreSessionLog(int64_t epoch);
};

#define FOCUS FocusService::getInstance()
