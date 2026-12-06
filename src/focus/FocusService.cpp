#include "FocusService.h"

#include <Arduino.h>
#include <CuePattern.h>
#include <HalBuzzer.h>
#include <HalStorage.h>
#include <Logging.h>
#include <TrustedTime.h>

FocusService FocusService::instance;

namespace {
constexpr char FOCUS_FILE[] = "/.crosspoint/focus.bin";
constexpr char FOCUS_TMP_FILE[] = "/.crosspoint/focus.bin.tmp";
constexpr char SETTINGS_FILE[] = "/.crosspoint/pomodoro.bin";
constexpr char SETTINGS_TMP_FILE[] = "/.crosspoint/pomodoro.bin.tmp";

// A session change that could not reach the SD card (USB Drive handoff) is kept here: RTC memory survives the
// software restart that ends the handoff, so restore() can pick it up and save it once storage is mounted.
constexpr uint32_t PENDING_MAGIC = 0x464F4350;  // "FOCP"
struct PendingRecord {
  uint32_t magic;
  uint8_t record[FocusSession::kRecordSize];
};
RTC_NOINIT_ATTR PendingRecord pendingRecord;

void clearPending() { pendingRecord.magic = 0; }

// Writes via a temp file and rename so a power cut never leaves a torn record.
bool writeAtomic(const char* const path, const char* const tmpPath, const uint8_t* const data, const size_t size) {
  if (!Storage.ready()) {
    LOG_ERR("FOC", "Storage not ready, %s not saved", path);
    return false;
  }
  HalFile file;
  if (!Storage.openFileForWrite("FOC", tmpPath, file)) {
    LOG_ERR("FOC", "Cannot open %s for writing", tmpPath);
    return false;
  }
  const size_t written = file.write(data, size);
  file.close();
  if (written != size) {
    LOG_ERR("FOC", "Short write to %s: %zu of %zu bytes", tmpPath, written, size);
    Storage.remove(tmpPath);
    return false;
  }
  if (!Storage.replaceFile(tmpPath, path)) {
    LOG_ERR("FOC", "Cannot replace %s", path);
    Storage.remove(tmpPath);
    return false;
  }
  return true;
}
}  // namespace

void FocusService::changed() {
  changeCount++;
  persist();
}

void FocusService::changedDeferred() {
  changeCount++;
  markPending();
}

// Keeps the current record in RTC memory and retries the card write later, so neither a detached card nor a failed
// write loses a change across a restart.
void FocusService::markPending() {
  persistPending = true;
  focus.serialise(pendingRecord.record);
  pendingRecord.magic = PENDING_MAGIC;
}

void FocusService::persist() {
  uint8_t record[FocusSession::kRecordSize];
  focus.serialise(record);
  if (!writeAtomic(FOCUS_FILE, FOCUS_TMP_FILE, record, sizeof(record))) {
    markPending();
    return;
  }
  persistPending = false;
  clearPending();  // only once the card holds this record
}

void FocusService::saveSettings() const {
  uint8_t record[PomodoroSettings::kRecordSize];
  pomodoroSettings.serialise(record);
  writeAtomic(SETTINGS_FILE, SETTINGS_TMP_FILE, record, sizeof(record));
}

void FocusService::loadSettings() {
  pomodoroSettings = PomodoroSettings();
  HalFile file;
  if (!Storage.openFileForRead("FOC", SETTINGS_FILE, file)) {
    LOG_DBG("FOC", "No saved Pomodoro settings, using defaults");
  } else {
    uint8_t record[PomodoroSettings::kRecordSize + 1];
    const int size = file.read(record, sizeof(record));
    file.close();
    if (size <= 0 || !PomodoroSettings::restore(record, static_cast<size_t>(size), pomodoroSettings)) {
      LOG_ERR("FOC", "Pomodoro settings record unreadable, using defaults");
    }
  }
  focus.setLengths(pomodoroSettings.workMinutes, pomodoroSettings.breakMinutes);
}

void FocusService::updateSettings(const PomodoroSettings& next) {
  pomodoroSettings.workMinutes = PomodoroSettings::clampWork(next.workMinutes);
  pomodoroSettings.breakMinutes = PomodoroSettings::clampBreak(next.breakMinutes);
  pomodoroSettings.soundOn = next.soundOn;
  if (!pomodoroSettings.soundOn) HAL_BUZZER.stop();  // Off silences a cue already playing
  pomodoroSettings.soundRepeats = PomodoroSettings::clampSoundRepeats(next.soundRepeats);
  focus.setLengths(pomodoroSettings.workMinutes, pomodoroSettings.breakMinutes);
  changeCount++;
  saveSettings();
  persist();  // the session record carries the lengths too
}

void FocusService::restore() {
  // The settings file wins over the lengths stored inside the session record.
  loadSettings();
  const PomodoroSettings saved = pomodoroSettings;
  // A change deferred during the USB Drive handoff is newer than the file on the card.
  const bool fromPending = pendingRecord.magic == PENDING_MAGIC;
  bool restored = false;
  if (fromPending) {
    restored = focus.restore(pendingRecord.record, sizeof(pendingRecord.record));
    if (!restored) {
      LOG_ERR("FOC", "Deferred focus record unreadable, falling back to the card");
      clearPending();
    }
  }
  if (!restored) {
    HalFile file;
    if (!Storage.openFileForRead("FOC", FOCUS_FILE, file)) {
      LOG_DBG("FOC", "No saved focus session");
      focus.setLengths(saved.workMinutes, saved.breakMinutes);
      return;
    }
    uint8_t record[FocusSession::kRecordSize + 1];
    const int size = file.read(record, sizeof(record));
    file.close();
    restored = size > 0 && focus.restore(record, static_cast<size_t>(size));
  }
  focus.setLengths(saved.workMinutes, saved.breakMinutes);  // a failed restore also resets the lengths
  if (!restored) {
    LOG_ERR("FOC", "Focus session record unreadable, starting idle");
    return;
  }
  changeCount++;
  if (fromPending) persist();  // storage is mounted again; the marker stays until this write succeeds

  // Catch up with the time spent asleep or off; a phase that ended meanwhile is a
  // late event, so no cue plays and the screen shows when it ended.
  const int64_t epoch = now();
  if (epoch == 0) {
    LOG_ERR("FOC", "Clock unset, restored session not advanced");
    return;
  }
  if (focus.advance(epoch).event != FocusSession::Event::None) persist();
}

int64_t FocusService::now() { return trustedtime::trustedNow(); }

void FocusService::tick(const bool storageUsable) {
  HAL_BUZZER.update();
  // Retry a deferred or failed write about once a second, not every loop pass.
  if (storageUsable && persistPending && millis() - lastPersistRetryMs >= 1000) {
    lastPersistRetryMs = millis();
    persist();
  }
  if (!focus.isRunning()) return;
  const unsigned long nowMs = millis();
  if (nowMs - lastTickMs < 1000) return;
  lastTickMs = nowMs;

  const int64_t epoch = now();
  if (epoch == 0) return;
  const FocusSession::EventResult result = focus.advance(epoch);
  if (result.event == FocusSession::Event::None) return;
  // While storage is detached (USB handoff) the write waits for the next tick that can reach it.
  if (storageUsable) {
    changed();
  } else {
    changedDeferred();
  }
  // Only on-time ends are audible; late ones (device was asleep) stay silent, and
  // so is everything while sound is off.
  if (result.late || !pomodoroSettings.soundOn) return;
  switch (result.event) {
    case FocusSession::Event::None:
      return;
    case FocusSession::Event::WorkEnded:
      HAL_BUZZER.play(cue::Cue::WorkEnded, pomodoroSettings.soundRepeats);
      return;
    case FocusSession::Event::BreakEnded:
      HAL_BUZZER.play(cue::Cue::BreakEnded, pomodoroSettings.soundRepeats);
      return;
  }
}

void FocusService::previewCue() const {
  if (!pomodoroSettings.soundOn) return;
  HAL_BUZZER.play(cue::Cue::WorkEnded, pomodoroSettings.soundRepeats);
}

void FocusService::stopCue() { HAL_BUZZER.stop(); }

bool FocusService::startWork() {
  const int64_t epoch = now();
  if (epoch == 0) {
    LOG_ERR("FOC", "Clock unset, cannot start a phase");
    return false;
  }
  focus.startWork(epoch);
  changed();
  return true;
}

bool FocusService::startNext() {
  const int64_t epoch = now();
  if (epoch == 0) {
    LOG_ERR("FOC", "Clock unset, cannot start a phase");
    return false;
  }
  focus.startNext(epoch);
  changed();
  return true;
}

void FocusService::pause() {
  const int64_t epoch = now();
  if (epoch == 0) {
    LOG_ERR("FOC", "Clock unset, command ignored");
    return;
  }
  focus.pause(epoch);
  changed();
}

void FocusService::resume() {
  const int64_t epoch = now();
  if (epoch == 0) {
    LOG_ERR("FOC", "Clock unset, command ignored");
    return;
  }
  focus.resume(epoch);
  changed();
}

void FocusService::skip() {
  const int64_t epoch = now();
  if (epoch == 0) {
    LOG_ERR("FOC", "Clock unset, command ignored");
    return;
  }
  focus.skip(epoch);
  changed();
}

void FocusService::stop() {
  focus.stop();
  changed();
}