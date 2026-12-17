#pragma once

#include <cstddef>
#include <cstdint>

// Quick "is any plain-GPIO nav button held" scan for HalGPIO::rawInputActive(). Pure: the caller supplies the
// pin list and a level reader, so the scan allocates nothing and runs on the host.
namespace digitalnav {

inline constexpr int8_t kNoPin = -1;

// Nav buttons are wired active-LOW (INPUT_PULLUP). readLevel(pin) returns true when the pin reads HIGH.
template <typename ReadHigh>
inline bool anyHeld(const int8_t* pins, size_t count, ReadHigh readHigh, bool activeHigh = false) {
  for (size_t i = 0; i < count; i++) {
    if (pins[i] < 0) continue;
    if (readHigh(pins[i]) == activeHigh) return true;
  }
  return false;
}

}  // namespace digitalnav
