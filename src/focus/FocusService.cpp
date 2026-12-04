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

void FocusService::restore() {
  HalFile file;
  if (!Storage.openFileForRead("FOC", FOCUS_FILE, file)) return;
  uint8_t record[FocusSession::kRecordSize + 1];
  const int size = file.read(record, sizeof(record));
  file.close();
  if (size <= 0 || !focus.restore(record, static_cast<size_t>(size))) return;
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
  // Only on-time ends are audible; late ones (device was asleep) stay silent.
  if (result.late) return;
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
