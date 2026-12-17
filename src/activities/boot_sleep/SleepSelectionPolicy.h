#pragma once

#include <algorithm>
#include <cstdint>
#include <memory>
#include <new>

#include "Logging.h"
#include "Memory.h"

// Pure policy for picking a random sleep image out of a pool counted by file extension alone.
// Only the picked candidate is validated; if it is invalid the whole pool is validated once into a
// one-bit-per-image map and the shuffle continues over valid entries only.
namespace sleepselection {

struct ShuffleState {
  uint32_t seed = 0;
  uint32_t state = 0;
  uint16_t indexesLeft = 0;
  uint16_t indexesTotal = 0;
};

// One bit per candidate. Allocation is fallible; check ok() before use.
class ValidityMap {
 public:
  explicit ValidityMap(const uint32_t count)
      : bytes_((count + 7u) / 8u), bits_(makeUniqueNoThrow<uint8_t[]>(allocBytes()) /* zero-initialised */) {
    if (!bits_) LOG_ERR("SLP", "OOM: sleep validity map (%u bytes)", static_cast<unsigned>(allocBytes()));
  }
  bool ok() const { return static_cast<bool>(bits_); }
  void set(const uint32_t index) { bits_[index >> 3] = static_cast<uint8_t>(bits_[index >> 3] | (1u << (index & 7u))); }
  bool test(const uint32_t index) const { return (bits_[index >> 3] >> (index & 7u)) & 1u; }

 private:
  // At least one byte, so an empty map still allocates and ok() stays meaningful.
  size_t allocBytes() const { return bytes_ ? bytes_ : 1; }

  uint32_t bytes_;  // declared before bits_, which is initialised from it
  std::unique_ptr<uint8_t[]> bits_;
};

constexpr uint8_t AVOID_REPEAT_LOOKBACK_MAX = 8;

// Advances the shuffle by one candidate in [0, count) and consumes it (indexesLeft is decremented).
// Every index is produced once per cycle (Hull-Dobell full-period LCG with cycle walking).
// A new cycle starts when the state is stale, picking a seed that avoids recently shown indexes.
// random(m) must return a value in [0, m). Requires count > 0.
template <typename Random>
uint16_t nextCandidate(const uint16_t count, ShuffleState& st, const uint8_t lookback, Random&& random) {
  uint32_t lcgM = 1;
  while (lcgM < count) lcgM <<= 1;
  uint32_t lcgC = (st.seed * 2u + 1u) % lcgM;
  uint16_t index = 0;

  if (st.indexesLeft == 0 || st.indexesTotal != count || st.indexesLeft > count || st.state >= lcgM) {
    uint16_t previousIndexes[AVOID_REPEAT_LOOKBACK_MAX];
    uint8_t previousCount = 0;
    const uint8_t window =
        static_cast<uint8_t>(std::min<uint16_t>(count / 2, std::min<uint8_t>(lookback, AVOID_REPEAT_LOOKBACK_MAX)));
    if (st.indexesLeft == 0 && st.indexesTotal == count && st.state < count) {
      // Invert the completed cycle (5 * 0xCCCCCCCD = 1 mod 2^32) to obtain recently shown indexes.
      static constexpr uint32_t LCG_MULTIPLIER_INVERSE = 0xCCCCCCCDu;
      uint32_t previousState = st.state;
      for (uint32_t step = 0; step < lcgM && previousCount < window; ++step) {
        if (previousState < count) previousIndexes[previousCount++] = static_cast<uint16_t>(previousState);
        previousState = (LCG_MULTIPLIER_INVERSE * (previousState - lcgC)) & (lcgM - 1u);
      }
    }

    st.indexesLeft = st.indexesTotal = count;
    const auto isPreviousIndex = [&](uint32_t i) {
      return std::find(previousIndexes, previousIndexes + previousCount, i) != previousIndexes + previousCount;
    };

    uint8_t bestOverlapCount = window + 1;
    const uint32_t prevSeed = st.seed;
    static constexpr uint8_t MAX_SEED_ATTEMPTS = 16;
    for (uint8_t attempt = 0; attempt < MAX_SEED_ATTEMPTS; ++attempt) {
      const uint32_t candidateSeed = static_cast<uint32_t>(random(lcgM));
      const uint32_t candidateC = (candidateSeed * 2u + 1u) % lcgM;
      uint32_t candidateState = candidateSeed;
      for (uint32_t step = 0; step < lcgM; ++step) {
        candidateState = (5u * candidateState + candidateC) % lcgM;
        if (candidateState < count && !isPreviousIndex(candidateState)) break;
      }

      const uint32_t firstState = candidateState;
      uint8_t overlapCount = 0;
      if (previousCount > 0 && candidateSeed == prevSeed) {
        overlapCount = window > 1 ? window / 2 : 1;
      } else {
        uint8_t generatedCount = 1;
        for (uint32_t step = 0; step < lcgM && generatedCount < window && previousCount > 0; ++step) {
          candidateState = (5u * candidateState + candidateC) % lcgM;
          if (candidateState >= count) continue;
          ++generatedCount;
          if (isPreviousIndex(candidateState)) ++overlapCount;
        }
      }

      if (overlapCount < bestOverlapCount) {
        bestOverlapCount = overlapCount;
        st.seed = candidateSeed;
        st.state = firstState;
      }
      if (overlapCount == 0) break;
    }
    index = static_cast<uint16_t>(st.state);
  } else {
    for (uint32_t attempt = 0; attempt < lcgM; ++attempt) {
      st.state = (5u * st.state + lcgC) % lcgM;
      if (st.state < count) {
        index = static_cast<uint16_t>(st.state);
        break;
      }
    }
  }
  st.indexesLeft = static_cast<uint16_t>(st.indexesLeft - 1);
  return index;
}

struct Choice {
  bool found = false;
  uint16_t index = 0;
};

// count: candidates counted by extension alone.
// isValid(index): validates one candidate.
// validateAll(ValidityMap&): validates every candidate once in directory order and sets bits of valid ones.
// On found, st holds the state to persist; otherwise st is unspecified and must not be persisted.
template <typename IsValid, typename ValidateAll, typename Random>
Choice chooseCandidate(const uint16_t count, ShuffleState& st, const uint8_t lookback, IsValid&& isValid,
                       ValidateAll&& validateAll, Random&& random) {
  Choice choice;
  if (count == 0) return choice;

  // The image returned by the previous call is the persisted state (always a returned index).
  const bool hasPrevious = st.indexesTotal == count && st.state < count;
  const uint32_t previous = st.state;

  ShuffleState work = st;
  const uint16_t pick = nextCandidate(count, work, lookback, random);
  if (isValid(pick)) {
    st = work;
    choice.found = true;
    choice.index = pick;
    return choice;
  }

  ValidityMap valid(count);
  if (!valid.ok()) {
    // No memory for the map: keep walking the shuffle, validating one candidate at a time, so the returned image
    // is the one consumed from the state. A repeat of the previous image is used only if nothing else is valid.
    ShuffleState repeatState;
    bool repeatFound = false;
    const uint32_t fallbackSteps = 2u * count + 2u;
    for (uint32_t step = 0; step < fallbackSteps; ++step) {
      const uint16_t candidate = nextCandidate(count, work, lookback, random);
      if (!isValid(candidate)) continue;
      if (hasPrevious && candidate == previous) {
        if (!repeatFound) {
          repeatFound = true;
          repeatState = work;
        }
        continue;
      }
      st = work;
      choice.found = true;
      choice.index = candidate;
      return choice;
    }
    if (repeatFound) {
      st = repeatState;
      choice.found = true;
      choice.index = static_cast<uint16_t>(previous);
    }
    return choice;
  }

  validateAll(valid);
  uint32_t validCount = 0;
  for (uint32_t i = 0; i < count; ++i) validCount += valid.test(i) ? 1u : 0u;
  if (validCount == 0) return choice;
  // Skipping invalid candidates can land on the previous image again; avoid that unless it is the only valid one.
  const bool avoidPrevious = hasPrevious && validCount > 1;

  // Two full cycles always reach a valid entry (a new cycle starts when the old one runs out).
  const uint32_t maxSteps = 2u * count + 2u;
  for (uint32_t step = 0; step < maxSteps; ++step) {
    const uint16_t candidate = nextCandidate(count, work, lookback, random);
    if (valid.test(candidate) && !(avoidPrevious && candidate == previous)) {
      st = work;
      choice.found = true;
      choice.index = candidate;
      return choice;
    }
  }
  return choice;
}

}  // namespace sleepselection
