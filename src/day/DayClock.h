#pragma once

#include <TrustedTime.h>

#include "Day.h"

// Firmware glue (not host-built): the current Day from the trusted clock. Read when a screen opens and before each
// tap, never on a timer.
namespace localday {

inline tasks::DayContext current() { return contextAt(trustedtime::trustedNow()); }

}  // namespace localday
