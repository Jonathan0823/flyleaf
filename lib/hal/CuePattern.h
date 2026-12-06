#pragma once

#include <cstddef>
#include <cstdint>

// Pure timing for the buzzer cues, kept free of hardware so it can be unit
// tested. A cue is a short motif (a list of steps; freqHz == 0 is silence) that
// repeats a chosen number of times with a pause between repeats. New cues (P11
// nudges) add a motif to the table below.
namespace cue {

enum class Cue : uint8_t { WorkEnded, BreakEnded };

struct Step {
  uint16_t freqHz;
  uint16_t durationMs;
};

// Work ended: a rising three-note chirp. Break ended: two longer, lower tones.
inline constexpr Step kWorkEnded[] = {{2000, 150}, {0, 50}, {2500, 150}, {0, 50}, {3000, 150}};
inline constexpr Step kBreakEnded[] = {{1800, 300}, {0, 150}, {1800, 300}};

// Silence between two repeats of a motif.
inline constexpr uint32_t kRepeatGapMs = 700;
// Upper bound on repeats, so a cue always ends on its own.
inline constexpr uint8_t kMaxRepeats = 10;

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

inline uint8_t clampRepeats(uint8_t repeats) { return repeats > kMaxRepeats ? kMaxRepeats : repeats; }

// Length of one motif.
inline uint32_t motifMs(Cue c) {
  const Pattern p = pattern(c);
  uint32_t total = 0;
  for (size_t i = 0; i < p.count; i++) total += p.steps[i].durationMs;
  return total;
}

// Length of the whole cue: repeats motifs with a gap between each two. Zero repeats is silent.
inline uint32_t totalMs(Cue c, uint8_t repeats) {
  repeats = clampRepeats(repeats);
  if (repeats == 0) return 0;
  return repeats * motifMs(c) + (repeats - 1) * kRepeatGapMs;
}

// True once the whole cue has played.
inline bool finished(Cue c, uint8_t repeats, uint32_t elapsedMs) { return elapsedMs >= totalMs(c, repeats); }

// Tone frequency that should sound elapsedMs after the cue started; 0 means silent
// (a gap, or the cue is over).
inline uint32_t freqAt(Cue c, uint8_t repeats, uint32_t elapsedMs) {
  if (finished(c, repeats, elapsedMs)) return 0;
  const uint32_t motif = motifMs(c);
  const uint32_t pos = elapsedMs % (motif + kRepeatGapMs);
  if (pos >= motif) return 0;  // pause between repeats
  const Pattern p = pattern(c);
  uint32_t start = 0;
  for (size_t i = 0; i < p.count; i++) {
    if (pos < start + p.steps[i].durationMs) return p.steps[i].freqHz;
    start += p.steps[i].durationMs;
  }
  return 0;
}

}  // namespace cue
