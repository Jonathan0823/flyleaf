#include "FocusService.h"

#include <Arduino.h>
#include <CuePattern.h>
#include <HalBuzzer.h>
#include <HalStorage.h>
#include <Logging.h>
#include <TrustedTime.h>
#include <esp_random.h>

#include "habits/HabitLinker.h"
#include "reading/ClockHint.h"
#include "records/JsonLine.h"
#include "records/Record.h"
#include "records/SdRecordIo.h"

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

focuslog::FocusLog& sessionLog() {
  static focuslog::FocusLog log(records::SdRecordIo::instance());
  return log;
}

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
    uint8_t record[PomodoroSettings::kRecordSize + 1];  // one spare byte detects an oversized file
    const int size = file.read(record, sizeof(record));
    file.close();
    if (size <= 0 || !PomodoroSettings::restore(record, static_cast<size_t>(size), pomodoroSettings)) {
      LOG_ERR("FOC", "Pomodoro settings record unreadable, using defaults");
    }
  }
  focus.setLengths(pomodoroSettings.workMinutes(), pomodoroSettings.breakMinutes());
}

void FocusService::updateSettings(const PomodoroSettings& next) {
  for (size_t i = 0; i < PomodoroSettings::kPresetCount; i++) {
    pomodoroSettings.presets[i].work = PomodoroSettings::clampWork(next.presets[i].work);
    pomodoroSettings.presets[i].rest = PomodoroSettings::clampBreak(next.presets[i].rest);
  }
  pomodoroSettings.selectPreset(next.selected);
  pomodoroSettings.soundOn = next.soundOn;
  if (!pomodoroSettings.soundOn) HAL_BUZZER.stop();  // Off silences a cue already playing
  pomodoroSettings.soundRepeats = PomodoroSettings::clampSoundRepeats(next.soundRepeats);
  focus.setLengths(pomodoroSettings.workMinutes(), pomodoroSettings.breakMinutes());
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
      focus.setLengths(saved.workMinutes(), saved.breakMinutes());
      return;
    }
    uint8_t record[FocusSession::kRecordSize + 1];
    const int size = file.read(record, sizeof(record));
    file.close();
    restored = size > 0 && focus.restore(record, static_cast<size_t>(size));
  }
  focus.setLengths(saved.workMinutes(), saved.breakMinutes());  // a failed restore also resets the lengths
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
  const FocusSession::EventResult caughtUp = focus.advance(epoch);
  if (caughtUp.event != FocusSession::Event::None) persist();
  restoreSessionLog(epoch);
  if (sessionOpen && !awaitingOutcome && focus.phase() == FocusSession::Phase::Work &&
      focus.status() == FocusSession::Status::AwaitingNext) {
    // The work phase ended while the device was off, or during a USB handoff that never wrote its end.
    logWorkEnded(focus.endTime(), true);
  }
}

void FocusService::restoreSessionLog(const int64_t epoch) {
  if (!records::clockIsSane(epoch) || focus.phase() != FocusSession::Phase::Work) return;
  focuslog::Entry open;
  if (!sessionLog().findOpen(epoch, open)) return;
  sessionOpen = true;
  openStart = open.start;
  openIntent = open.intent;
  openTaskId = open.taskId;
  awaitingOutcome = open.end != 0 && focus.status() == FocusSession::Status::AwaitingNext;
}

void FocusService::logWorkStarted(const int64_t epoch) {
  sessionOpen = false;
  awaitingOutcome = false;
  endPending = false;
  openIntent = nextIntent;
  openTaskId = nextTaskId;
  nextIntent.clear();
  nextTaskId.clear();
  if (!records::clockIsSane(epoch)) {           // an unset clock: the timer works, nothing is recorded
    reading::clockHint().noteSessionSkipped();  // Home then asks for the clock
    return;
  }
  const focuslog::FocusLog::Result r =
      sessionLog().begin(epoch, esp_random() & 0x3FFFFFFFu, focus.phaseLengthSeconds(), openIntent, openTaskId);
  if (r != focuslog::FocusLog::Result::Ok) {
    LOG_ERR("FOC", "Focus Session not recorded (%d)", static_cast<int>(r));
    return;
  }
  sessionOpen = true;
  openStart = epoch;
}

void FocusService::logWorkEnded(const int64_t endedAt, const bool completed) {
  if (!sessionOpen) return;
  endPending = false;
  const focuslog::FocusLog::Result r = sessionLog().end(now(), endedAt, completed);
  if (r != focuslog::FocusLog::Result::Ok) {
    LOG_ERR("FOC", "Focus Session end not recorded (%d)", static_cast<int>(r));
    using Result = focuslog::FocusLog::Result;
    if (r == Result::NothingOpen || r == Result::NewerSchema) {
      sessionOpen = false;  // retrying cannot help
    } else {
      // Keep the end time and status: tick() retries the same write when storage is usable.
      endPending = true;
      pendingEndedAt = endedAt;
      pendingCompleted = completed;
    }
    return;
  }
  awaitingOutcome = true;
  if (completed) {
    // The Linked Habit check runs once per finished work phase (the timer ran out), never on a timer.
    habitlinker::onFocusCompleted(openStart);
  }
}

void FocusService::logStopped(const int64_t epoch) {
  if (sessionOpen) {
    const focuslog::FocusLog::Result r = sessionLog().closeUnanswered(epoch);
    if (r != focuslog::FocusLog::Result::Ok)
      LOG_ERR("FOC", "Focus Session close not recorded (%d)", static_cast<int>(r));
  }
  sessionOpen = false;
  awaitingOutcome = false;
  endPending = false;
  openIntent.clear();
  openTaskId.clear();
}

void FocusService::setIntent(const std::string_view text, const std::string_view taskId) {
  nextIntent = records::truncateUtf8(text, focuslog::kMaxIntentBytes);
  nextTaskId = std::string(taskId);
  changeCount++;
}

void FocusService::clearIntent() { setIntent("", ""); }

bool FocusService::canSetIntent() const {
  return focus.phase() == FocusSession::Phase::Idle ||
         (focus.phase() == FocusSession::Phase::Break && focus.status() == FocusSession::Status::AwaitingNext);
}

const std::string& FocusService::shownIntent() const {
  return focus.phase() == FocusSession::Phase::Work ? openIntent : nextIntent;
}

bool FocusService::answerOutcome(const focuslog::Outcome outcome) {
  if (!awaitingOutcome) return false;
  const focuslog::FocusLog::Result r = sessionLog().answer(now(), outcome);
  if (r != focuslog::FocusLog::Result::Ok) {
    // The question stays open so the owner can answer again; starting the next phase still closes it.
    LOG_ERR("FOC", "Outcome not recorded (%d)", static_cast<int>(r));
    return false;
  }
  awaitingOutcome = false;
  sessionOpen = false;
  changeCount++;
  return true;
}

int64_t FocusService::now() { return trustedtime::trustedNow(); }

void FocusService::tick(const bool storageUsable) {
  HAL_BUZZER.update();
  // Retry a deferred or failed write about once a second, not every loop pass.
  if (storageUsable && persistPending && millis() - lastPersistRetryMs >= 1000) {
    lastPersistRetryMs = millis();
    persist();
  }
  if (storageUsable && endPending && millis() - lastEndRetryMs >= 1000) {
    lastEndRetryMs = millis();
    logWorkEnded(pendingEndedAt, pendingCompleted);  // a work-end that failed or came during a USB handoff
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
    if (result.event == FocusSession::Event::WorkEnded) logWorkEnded(focus.endTime(), true);
  } else {
    changedDeferred();
    if (result.event == FocusSession::Event::WorkEnded && sessionOpen) {
      endPending = true;
      pendingEndedAt = focus.endTime();
      pendingCompleted = true;
    }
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
  logStopped(epoch);  // a Session still open from before is closed first
  focus.startWork(epoch);
  changed();
  logWorkStarted(epoch);
  return true;
}

bool FocusService::startNext() {
  const int64_t epoch = now();
  if (epoch == 0) {
    LOG_ERR("FOC", "Clock unset, cannot start a phase");
    return false;
  }
  logStopped(epoch);  // an unanswered Outcome is closed here
  focus.startNext(epoch);
  changed();
  if (focus.phase() == FocusSession::Phase::Work) logWorkStarted(epoch);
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
  const bool wasWork =
      focus.phase() == FocusSession::Phase::Work && focus.status() != FocusSession::Status::AwaitingNext;
  focus.skip(epoch);
  changed();
  if (wasWork) logWorkEnded(epoch, false);
}

void FocusService::stop() {
  focus.stop();
  changed();
  logStopped(now());
}