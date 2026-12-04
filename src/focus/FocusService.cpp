#include "FocusService.h"

#include <Arduino.h>
#include <TrustedTime.h>

FocusService FocusService::instance;

int64_t FocusService::now() const { return trustedtime::trustedNow(); }

void FocusService::tick() {
  if (!focus.isRunning()) return;
  const unsigned long nowMs = millis();
  if (nowMs - lastTickMs < 1000) return;
  lastTickMs = nowMs;

  const int64_t epoch = now();
  if (epoch == 0) return;
  if (focus.advance(epoch).event != FocusSession::Event::None) changeCount++;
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
