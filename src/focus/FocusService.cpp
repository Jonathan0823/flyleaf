#include "FocusService.h"

#include <Arduino.h>
#include <CuePattern.h>
#include <HalBuzzer.h>
#include <HalStorage.h>
#include <TrustedTime.h>

FocusService FocusService::instance;

namespace {
constexpr char FOCUS_FILE[] = "/.crosspoint/focus.bin";
constexpr char FOCUS_TMP_FILE[] = "/.crosspoint/focus.bin.tmp";
constexpr char SETTINGS_FILE[] = "/.crosspoint/pomodoro.bin";
constexpr char SETTINGS_TMP_FILE[] = "/.crosspoint/pomodoro.bin.tmp";
}  // namespace

void FocusService::changed() {
  changeCount++;
  persist();
}

void FocusService::persist() const {
  if (!Storage.ready()) return;
  uint8_t record[FocusSession::kRecordSize];
  focus.serialise(record);
  HalFile file;
  if (!Storage.openFileForWrite("FOC", FOCUS_TMP_FILE, file)) return;
  const size_t written = file.write(record, sizeof(record));
  file.close();
  if (written != sizeof(record) || !Storage.replaceFile(FOCUS_TMP_FILE, FOCUS_FILE)) {
    Storage.remove(FOCUS_TMP_FILE);
  }
}

void FocusService::saveSettings() const {
  if (!Storage.ready()) return;
  uint8_t record[PomodoroSettings::kRecordSize];
  pomodoroSettings.serialise(record);
  HalFile file;
  if (!Storage.openFileForWrite("FOC", SETTINGS_TMP_FILE, file)) return;
  const size_t written = file.write(record, sizeof(record));
  file.close();
  if (written != sizeof(record) || !Storage.replaceFile(SETTINGS_TMP_FILE, SETTINGS_FILE)) {
    Storage.remove(SETTINGS_TMP_FILE);
  }
}

void FocusService::loadSettings() {
  pomodoroSettings = PomodoroSettings();
  HalFile file;
  if (Storage.openFileForRead("FOC", SETTINGS_FILE, file)) {
    uint8_t record[PomodoroSettings::kRecordSize + 1];
    const int size = file.read(record, sizeof(record));
    file.close();
    if (size > 0) PomodoroSettings::restore(record, static_cast<size_t>(size), pomodoroSettings);
  }
  focus.setLengths(pomodoroSettings.workMinutes, pomodoroSettings.breakMinutes);
}

void FocusService::updateSettings(const PomodoroSettings& next) {
  pomodoroSettings.workMinutes = PomodoroSettings::clampWork(next.workMinutes);
  pomodoroSettings.breakMinutes = PomodoroSettings::clampBreak(next.breakMinutes);
  pomodoroSettings.soundOn = next.soundOn;
  focus.setLengths(pomodoroSettings.workMinutes, pomodoroSettings.breakMinutes);
  changeCount++;
  saveSettings();
  persist();  // the session record carries the lengths too
}

void FocusService::restore() {
  // The settings file wins over the lengths stored inside the session record.
  loadSettings();
  const PomodoroSettings saved = pomodoroSettings;
  HalFile file;
  if (!Storage.openFileForRead("FOC", FOCUS_FILE, file)) return;
  uint8_t record[FocusSession::kRecordSize + 1];
  const int size = file.read(record, sizeof(record));
  file.close();
  if (size <= 0 || !focus.restore(record, static_cast<size_t>(size))) {
    focus.setLengths(saved.workMinutes, saved.breakMinutes);  // a failed restore resets the lengths
    return;
  }
  focus.setLengths(saved.workMinutes, saved.breakMinutes);
  changeCount++;

  // Catch up with the time spent asleep or off; a phase that ended meanwhile is a
  // late event, so no cue plays and the screen shows when it ended.
  const int64_t epoch = now();
  if (epoch == 0) return;
  if (focus.advance(epoch).event != FocusSession::Event::None) persist();
}

int64_t FocusService::now() { return trustedtime::trustedNow(); }

void FocusService::tick() {
  HAL_BUZZER.update();
  if (!focus.isRunning()) return;
  const unsigned long nowMs = millis();
  if (nowMs - lastTickMs < 1000) return;
  lastTickMs = nowMs;

  const int64_t epoch = now();
  if (epoch == 0) return;
  const FocusSession::EventResult result = focus.advance(epoch);
  if (result.event == FocusSession::Event::None) return;
  changed();
  // Only on-time ends are audible; late ones (device was asleep) stay silent, and
  // so is everything while sound is off.
  if (result.late || !pomodoroSettings.soundOn) return;
  HAL_BUZZER.play(result.event == FocusSession::Event::WorkEnded ? cue::Cue::WorkEnded : cue::Cue::BreakEnded);
}

bool FocusService::startWork() {
  const int64_t epoch = now();
  if (epoch == 0) return false;
  focus.startWork(epoch);
  changed();
  return true;
}

bool FocusService::startNext() {
  const int64_t epoch = now();
  if (epoch == 0) return false;
  focus.startNext(epoch);
  changed();
  return true;
}

void FocusService::pause() {
  const int64_t epoch = now();
  if (epoch == 0) return;
  focus.pause(epoch);
  changed();
}

void FocusService::resume() {
  const int64_t epoch = now();
  if (epoch == 0) return;
  focus.resume(epoch);
  changed();
}

void FocusService::skip() {
  const int64_t epoch = now();
  if (epoch == 0) return;
  focus.skip(epoch);
  changed();
}

void FocusService::stop() {
  focus.stop();
  changed();
}
