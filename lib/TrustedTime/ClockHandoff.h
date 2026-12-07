#pragma once

#include <cstdint>

// Hands network time to the RTC chip without letting the periodic RTC resync undo it. Hardware-free,
// so it is host-tested: SNTP records the synced epoch with a monotonic timestamp, and the main loop
// writes that epoch, carried forward, into the RTC before the RTC may set the system clock again.
namespace clockhandoff {

// The latest SNTP sync: its epoch, the monotonic time (us) it was taken at, and a per-sync counter.
struct NetworkTime {
  int64_t epoch = 0;
  int64_t atUs = 0;
  uint32_t generation = 0;  // 0 until the first sync
};

// The synced epoch carried forward to monoUs. Independent of the system clock, which a resync may
// have stepped back to the old RTC time after the sync landed.
inline int64_t projectedEpoch(const NetworkTime& t, const int64_t monoUs) {
  const int64_t elapsedUs = monoUs > t.atUs ? monoUs - t.atUs : 0;
  return t.epoch + elapsedUs / 1000000;
}

enum class Step : uint8_t { None, WriteNetworkTime, ResyncFromRtc };

// What the main loop does with the clocks on one pass.
class Planner {
 public:
  static constexpr uint32_t kPeriodMs = 60000;

  Step next(const uint32_t latestGeneration, const uint32_t nowMs) {
    const bool due = !started || nowMs - lastMs >= kPeriodMs;
    if (latestGeneration != storedGeneration) {
      // A new sync is written at once and a failed write retries each period. The RTC resync waits
      // meanwhile: it would pull the system clock back onto the uncorrected chip.
      if (latestGeneration == triedGeneration && !due) return Step::None;
      triedGeneration = latestGeneration;
      mark(nowMs);
      return Step::WriteNetworkTime;
    }
    if (!due) return Step::None;
    mark(nowMs);
    return Step::ResyncFromRtc;
  }

  // The RTC holds this sync. An older generation never clears a newer one.
  void written(const uint32_t generation) {
    if (generation - storedGeneration < 0x80000000u) storedGeneration = generation;
  }

 private:
  void mark(const uint32_t nowMs) {
    started = true;
    lastMs = nowMs;
  }

  bool started = false;
  uint32_t lastMs = 0;
  uint32_t storedGeneration = 0;
  uint32_t triedGeneration = 0;
};

// One main-loop pass with the clocks behind `clocks`: setSystemClock(int64_t), writeRtc(int64_t) -> bool and
// readRtc(int64_t&) -> bool.
template <typename Clocks>
void runPass(Planner& planner, const NetworkTime& network, const uint32_t nowMs, const int64_t monoUs, Clocks& clocks) {
  switch (planner.next(network.generation, nowMs)) {
    case Step::None:
      return;
    case Step::WriteNetworkTime: {
      const int64_t epoch = projectedEpoch(network, monoUs);
      // The system clock first: a resync that ran after the sync stepped it back to the old RTC time,
      // and a failed RTC write must not leave it there until the retry.
      clocks.setSystemClock(epoch);
      if (clocks.writeRtc(epoch)) planner.written(network.generation);
      return;
    }
    case Step::ResyncFromRtc: {
      int64_t rtcEpoch = 0;
      if (clocks.readRtc(rtcEpoch)) clocks.setSystemClock(rtcEpoch);
      return;
    }
  }
}

}  // namespace clockhandoff
