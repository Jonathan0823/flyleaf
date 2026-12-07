#pragma once

#include <cstdint>

#include "CuePattern.h"

// Non-blocking buzzer cues. play() starts the first tone; update() is called
// from the main loop and steps or stops the tone; stop() silences a cue early.
// Boards without a buzzer (and the emulator) get a no-op.
class HalBuzzer {
 public:
  static HalBuzzer& getInstance() { return instance; }

  // Plays the cue's motif the given number of times (clamped to cue::kMaxRepeats); 0 plays nothing.
  void play(cue::Cue c, uint8_t repeats);
  void update();
  void stop();
  // True while a cue is sounding. The LEDC tone stops in light sleep, so the idle loop must not sleep.
  bool isPlaying() const { return playing; }

 private:
  static HalBuzzer instance;

  bool playing = false;
  cue::Cue current = cue::Cue::WorkEnded;
  uint8_t repeats = 1;
  unsigned long startMs = 0;
  uint32_t lastFreq = 0;
};

#define HAL_BUZZER HalBuzzer::getInstance()
