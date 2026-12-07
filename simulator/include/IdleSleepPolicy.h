#pragma once
// Simulator-only: lib/hal is in lib_ignore for the simulator envs, so expose the pure idle-sleep policy
// header through the simulator include dir.
#include "../../lib/hal/IdleSleepPolicy.h"
