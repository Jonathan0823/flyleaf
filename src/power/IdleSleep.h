#pragma once

#include <cstdint>

// Idle wait for the tail of the main loop, decided by lib/hal/IdleSleepPolicy.h. Returns false when the
// pre-existing idle tail must run instead. msToAutoSleep is the time left to the deep-sleep timeout.
bool runIdleSleep(unsigned long idleMs, uint32_t msToAutoSleep, bool holdsCpu);
