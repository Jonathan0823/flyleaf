#pragma once

#include <atomic>
#include <cstdint>

#include "records/Record.h"

// "Set the clock" hint for Home (issue #55): a Reading Session that was not saved because the clock isn't sane
// (before 2026) raises the flag; Home shows the hint while the flag is up and the clock is still not sane.
// Setting the clock clears it without further bookkeeping. RAM only: a reboot forgets it, which is fine.
namespace reading {

class ClockHint {
 public:
  void noteSessionSkipped() { skipped.store(true, std::memory_order_relaxed); }
  bool shouldShow(const int64_t trustedNow) const {
    return skipped.load(std::memory_order_relaxed) && !records::clockIsSane(trustedNow);
  }
  void clear() { skipped.store(false, std::memory_order_relaxed); }

 private:
  std::atomic<bool> skipped{false};
};

// The firmware-wide flag.
inline ClockHint& clockHint() {
  static ClockHint hint;
  return hint;
}

}  // namespace reading
