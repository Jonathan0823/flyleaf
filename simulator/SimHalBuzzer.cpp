// Simulator-only stand-in for lib/hal/HalBuzzer.cpp (lib/hal is ignored by the
// simulator envs). The desktop build has no buzzer; log the cue so Pomodoro
// phase-end behaviour is still observable in the console.
#include <HalBuzzer.h>
#include <Logging.h>

HalBuzzer HalBuzzer::instance;

void HalBuzzer::play(cue::Cue c, uint8_t count) {
  LOG_INF("BUZ", "cue %d x%d (no buzzer in the simulator)", static_cast<int>(c), static_cast<int>(count));
}

void HalBuzzer::update() {}

void HalBuzzer::stop() {}
