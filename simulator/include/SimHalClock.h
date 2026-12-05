#pragma once

#include <cstddef>
#include <ctime>

// Simulator-only counterpart of HalClock::formatEpoch (lib/hal/HalClock.cpp). The
// simulator ships its own HalClock without it. Same output: "HH:MM" or "H:MM AM/PM"
// for a UTC epoch in the process TZ.
namespace simflyleaf {
bool formatEpoch(char* buf, size_t bufSize, time_t utcEpoch, bool use12Hour);
}
