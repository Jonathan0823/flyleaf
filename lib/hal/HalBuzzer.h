#pragma once

#include <cstdint>

#include "CuePattern.h"

// Non-blocking phase-end cues. play() starts the first tone; update() is called
// from the main loop and steps or stops the tone. Boards without a buzzer (and
// the emulator) get a no-op.
class HalBuzzer {
 public:
  static HalBuzzer& getInstance() { return instance; }

  void play(cue::Cue c);
  void update();

 private:
  static HalBuzzer instance;

  bool playing = false;
  cue::Cue current = cue::Cue::WorkEnded;
  unsigned long startMs = 0;
  uint32_t lastFreq = 0;
};

#define HAL_BUZZER HalBuzzer::getInstance()
