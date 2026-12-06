#include "HalBuzzer.h"

#include <BoardConfig.h>

#if FREEINK_CAP_BUZZER && !CROSSPOINT_EMULATED
#include <Arduino.h>
#include <Buzzer.h>
#endif

HalBuzzer HalBuzzer::instance;

#if FREEINK_CAP_BUZZER && !CROSSPOINT_EMULATED

namespace {
Buzzer buzzer;
}

void HalBuzzer::play(cue::Cue c, uint8_t count) {
  if (cue::clampRepeats(count) == 0) return;
  if (!buzzer.present() && !buzzer.begin()) return;
  current = c;
  repeats = cue::clampRepeats(count);
  startMs = millis();
  playing = true;
  lastFreq = 0;
  update();
}

void HalBuzzer::update() {
  if (!playing) return;
  const uint32_t elapsed = millis() - startMs;
  const uint32_t freq = cue::freqAt(current, repeats, elapsed);
  if (freq != lastFreq) {
    // Duration 0 starts a continuous tone without blocking.
    if (freq == 0) {
      buzzer.noTone();
    } else {
      buzzer.tone(freq, 0);
    }
    lastFreq = freq;
  }
  if (cue::finished(current, repeats, elapsed)) stop();
}

void HalBuzzer::stop() {
  if (!playing) return;
  buzzer.noTone();
  playing = false;
  lastFreq = 0;
}

#else

void HalBuzzer::play(cue::Cue c, uint8_t count) {
  (void)c;
  (void)count;
}
void HalBuzzer::update() {}
void HalBuzzer::stop() {}

#endif
