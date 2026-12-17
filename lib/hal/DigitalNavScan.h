#pragma once

#include <cstddef>
#include <cstdint>

// Quick "is any plain-GPIO nav button held" scan for HalGPIO::rawInputActive(). Pure: the caller supplies the
// pin list and a level reader, so the scan allocates nothing and runs on the host.
namespace digitalnav {

// Nav buttons are wired active-LOW (INPUT_PULLUP), matching the SDK's getDigitalState. BoardConfig has no per-pin
// polarity, so none is configurable here. readHigh(pin) returns true when the pin reads HIGH. Pins below zero are
// unassigned and skipped.
template <typename ReadHigh>
inline bool anyHeld(const int8_t* pins, size_t count, ReadHigh readHigh) {
  for (size_t i = 0; i < count; i++) {
    if (pins[i] < 0) continue;
    if (!readHigh(pins[i])) return true;
  }
  return false;
}

}  // namespace digitalnav
