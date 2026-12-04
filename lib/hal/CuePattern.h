#pragma once

#include <cstddef>
#include <cstdint>

// Pure timing for the phase-end buzzer cues, kept free of hardware so it can be
// unit tested. A cue is a list of steps; freqHz == 0 is silence.
namespace cue {

enum class Cue : uint8_t { WorkEnded, BreakEnded };

struct Step {
  uint16_t freqHz;
  uint16_t durationMs;
};

// Work ended: two short beeps. Break ended: one longer, lower beep.
inline constexpr Step kWorkEnded[] = {{2000, 120}, {0, 100}, {2000, 120}};
inline constexpr Step kBreakEnded[] = {{1500, 500}};

struct Pattern {
  const Step* steps;
  size_t count;
};

inline Pattern pattern(Cue c) {
  switch (c) {
    case Cue::WorkEnded:
      return {kWorkEnded, sizeof(kWorkEnded) / sizeof(Step)};
    case Cue::BreakEnded:
      return {kBreakEnded, sizeof(kBreakEnded) / sizeof(Step)};
  }
  return {nullptr, 0};
}

inline const Step* steps(Cue c) { return pattern(c).steps; }
inline size_t stepCount(Cue c) { return pattern(c).count; }

inline uint32_t totalMs(Cue c) {
  uint32_t total = 0;
  const Step* s = steps(c);
  for (size_t i = 0; i < stepCount(c); i++) total += s[i].durationMs;
  return total;
}

// True once the whole pattern has played.
inline bool finished(Cue c, uint32_t elapsedMs) { return elapsedMs >= totalMs(c); }

// Tone frequency that should sound elapsedMs after the cue started; 0 means silent
// (a gap, or the pattern is over).
inline uint32_t freqAt(Cue c, uint32_t elapsedMs) {
  const Step* s = steps(c);
  uint32_t start = 0;
  for (size_t i = 0; i < stepCount(c); i++) {
    if (elapsedMs < start + s[i].durationMs) return s[i].freqHz;
    start += s[i].durationMs;
  }
  return 0;
}

}  // namespace cue
