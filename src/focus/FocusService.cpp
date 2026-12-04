#include "FocusService.h"

#include <Arduino.h>
#include <CuePattern.h>
#include <HalBuzzer.h>
#include <TrustedTime.h>

FocusService FocusService::instance;

int64_t FocusService::now() const { return trustedtime::trustedNow(); }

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
  changeCount++;
  // Only on-time ends are audible; late ones (device was asleep) stay silent.
  if (result.late) return;
  HAL_BUZZER.play(result.event == FocusSession::Event::WorkEnded ? cue::Cue::WorkEnded : cue::Cue::BreakEnded);
}

bool FocusService::startWork() {
  const int64_t epoch = now();
  if (epoch == 0) return false;
  focus.startWork(epoch);
  changeCount++;
  return true;
}

bool FocusService::startNext() {
  const int64_t epoch = now();
  if (epoch == 0) return false;
  focus.startNext(epoch);
  changeCount++;
  return true;
}

void FocusService::pause() {
  const int64_t epoch = now();
  if (epoch == 0) return;
  focus.pause(epoch);
  changeCount++;
}

void FocusService::resume() {
  const int64_t epoch = now();
  if (epoch == 0) return;
  focus.resume(epoch);
  changeCount++;
}

void FocusService::skip() {
  const int64_t epoch = now();
  if (epoch == 0) return;
  focus.skip(epoch);
  changeCount++;
}

void FocusService::stop() {
  focus.stop();
  changeCount++;
}
