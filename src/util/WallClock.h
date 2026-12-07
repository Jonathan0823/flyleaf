#pragma once

#include <cstddef>
#include <ctime>

// The wall clock every screen shows: Home, the desk screen and the status bar read it here so they
// always agree. The RTC chip comes first; the system clock drifts while the CPU is in light sleep,
// so it is only the fallback on a board without an RTC.
namespace wallclock {

// Local time in the configured timezone. False when neither clock is known.
bool localNow(struct tm& out);

// localNow() as "HH:MM" (needs >= 6 bytes) or "H:MM AM" (needs >= 9 bytes). False when no clock is
// known or the buffer is too small.
bool formatNow(char* buf, size_t size, bool use12Hour);

}  // namespace wallclock
