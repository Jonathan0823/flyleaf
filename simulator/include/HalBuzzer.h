#pragma once
// Simulator-only: lib/hal is in lib_ignore for the simulator envs, so expose the
// Flyleaf buzzer header through a dedicated include dir. (Adding lib/hal itself
// to the include path would shadow the simulator's own HalClock.h.)
#include "../../lib/hal/HalBuzzer.h"
