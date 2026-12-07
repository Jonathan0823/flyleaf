#include <gtest/gtest.h>

#include "IdleSleepPolicy.h"

using idlesleep::Action;
using idlesleep::Inputs;
using idlesleep::Plan;

namespace {

Inputs idleScreen(uint32_t idleMs) {
  Inputs in;
  in.idleMs = idleMs;
  return in;
}

// A long-sleep screen with every wake line armable and at rest.
Inputs longSleepReady(uint32_t msToDeadline) {
  Inputs in = idleScreen(5000);
  in.longSleepScreen = true;
  in.wakeSourcesIdle = true;
  in.msToDeadline = msToDeadline;
  return in;
}

// Raising one guard on an otherwise sleepy screen must hand the loop back to the legacy tail.
void expectLegacy(bool Inputs::* guard) {
  Inputs in = longSleepReady(idlesleep::kNoDeadline);
  in.idleMs = 60000;
  in.*guard = true;
  EXPECT_EQ(idlesleep::plan(in).action, Action::Legacy);
}

}  // namespace

TEST(IdleSleepPolicy, FreshActivityPollsAtFullSpeed) {
  const Plan p = idlesleep::plan(idleScreen(0));
  EXPECT_EQ(p.action, Action::Poll);
  EXPECT_FALSE(p.lowPower);
  EXPECT_EQ(p.ms, 10u);
}

TEST(IdleSleepPolicy, DownclocksAtHalfASecondButKeepsPolling) {
  const Plan before = idlesleep::plan(idleScreen(499));
  EXPECT_FALSE(before.lowPower);
  const Plan at = idlesleep::plan(idleScreen(500));
  EXPECT_EQ(at.action, Action::Poll);
  EXPECT_TRUE(at.lowPower);
  EXPECT_EQ(at.ms, 10u);
}

TEST(IdleSleepPolicy, LightSleepsInFiftyMsSlicesFromOneSecond) {
  const Plan before = idlesleep::plan(idleScreen(999));
  EXPECT_EQ(before.action, Action::Poll);
  const Plan at = idlesleep::plan(idleScreen(1000));
  EXPECT_EQ(at.action, Action::Sleep);
  EXPECT_EQ(at.ms, 50u);
  EXPECT_FALSE(at.lowPower);  // race to sleep at the normal clock
}

TEST(IdleSleepPolicy, EveryScreenSlicesWithoutOptingIn) {
  Inputs in = idleScreen(60000);
  in.wakeSourcesIdle = true;
  in.longSleepScreen = false;
  const Plan p = idlesleep::plan(in);
  EXPECT_EQ(p.action, Action::Sleep);
  EXPECT_EQ(p.ms, 50u);
}

TEST(IdleSleepPolicy, LockHeldKeepsTheCpuUp) { expectLegacy(&Inputs::lockHeld); }

TEST(IdleSleepPolicy, WifiOnKeepsTheCpuUp) { expectLegacy(&Inputs::wifiOn); }

TEST(IdleSleepPolicy, BleOnKeepsTheCpuUp) { expectLegacy(&Inputs::bleOn); }

TEST(IdleSleepPolicy, UsbPoweredKeepsTheCpuUp) { expectLegacy(&Inputs::usbPowered); }

TEST(IdleSleepPolicy, BuzzerPlayingKeepsTheCpuUp) { expectLegacy(&Inputs::buzzerPlaying); }

TEST(IdleSleepPolicy, FingerDownKeepsTheCpuUp) { expectLegacy(&Inputs::fingerDown); }

TEST(IdleSleepPolicy, SkipLoopDelayKeepsTheCpuUp) { expectLegacy(&Inputs::skipLoopDelay); }

TEST(IdleSleepPolicy, NavButtonsThatCannotWakeKeepRawPolling) { expectLegacy(&Inputs::navCannotWake); }

TEST(IdleSleepPolicy, PreventAutoSleepKeepsTheCpuUp) { expectLegacy(&Inputs::preventAutoSleep); }

TEST(IdleSleepPolicy, SdWritePendingKeepsTheCpuUp) { expectLegacy(&Inputs::sdWritePending); }

TEST(IdleSleepPolicy, ExclusiveStorageKeepsTheCpuUp) { expectLegacy(&Inputs::exclusiveStorage); }

TEST(IdleSleepPolicy, HoldsCpuKeepsTheCpuUp) { expectLegacy(&Inputs::holdsCpu); }

TEST(IdleSleepPolicy, DebouncePendingRepollsFastInsteadOfSleeping) {
  Inputs in = idleScreen(5000);
  in.debouncePending = true;
  const Plan p = idlesleep::plan(in);
  EXPECT_EQ(p.action, Action::Poll);
  EXPECT_EQ(p.ms, 10u);
  EXPECT_FALSE(p.lowPower);
}

TEST(IdleSleepPolicy, TiltActiveStillSleepsInFiftyMsSlices) {
  Inputs in = idleScreen(60000);
  in.tiltActive = true;
  const Plan p = idlesleep::plan(in);
  EXPECT_EQ(p.action, Action::Sleep);
  EXPECT_EQ(p.ms, 50u);
}

TEST(IdleSleepPolicy, NearDeadlineShortensTheSlice) {
  Inputs in = idleScreen(5000);
  in.msToDeadline = 20;
  const Plan p = idlesleep::plan(in);
  EXPECT_EQ(p.action, Action::Sleep);
  EXPECT_EQ(p.ms, 20u);
}

TEST(IdleSleepPolicy, FarDeadlineNeverLengthensTheSlice) {
  Inputs in = idleScreen(5000);
  in.msToDeadline = 30000;
  EXPECT_EQ(idlesleep::plan(in).ms, 50u);
}

TEST(IdleSleepPolicy, DueDeadlinePollsInsteadOfSleeping) {
  Inputs in = idleScreen(5000);
  in.msToDeadline = 0;
  EXPECT_EQ(idlesleep::plan(in).action, Action::Poll);
}

TEST(IdleSleepPolicy, NearAutoSleepShortensTheSlice) {
  Inputs in = idleScreen(5000);
  in.msToAutoSleep = 20;
  const Plan p = idlesleep::plan(in);
  EXPECT_EQ(p.action, Action::Sleep);
  EXPECT_EQ(p.ms, 20u);
}

TEST(IdleSleepPolicy, DueAutoSleepPollsInsteadOfSleeping) {
  Inputs in = longSleepReady(idlesleep::kNoDeadline);
  in.msToAutoSleep = 0;
  EXPECT_EQ(idlesleep::plan(in).action, Action::Poll);
}

TEST(IdleSleepPolicy, LongSleepNeedsAScreenThatOptsIn) {
  Inputs in = longSleepReady(idlesleep::kNoDeadline);
  EXPECT_TRUE(idlesleep::longSleepAllowed(in));
  in.longSleepScreen = false;
  EXPECT_FALSE(idlesleep::longSleepAllowed(in));
  const Plan p = idlesleep::plan(in);
  EXPECT_EQ(p.action, Action::Sleep);
  EXPECT_EQ(p.ms, 50u);
}

TEST(IdleSleepPolicy, TiltActiveDeniesLongSleeps) {
  Inputs in = longSleepReady(20000);
  in.tiltActive = true;
  EXPECT_FALSE(idlesleep::longSleepAllowed(in));
  const Plan p = idlesleep::plan(in);
  EXPECT_EQ(p.action, Action::Sleep);
  EXPECT_EQ(p.ms, 50u);
}

TEST(IdleSleepPolicy, WakeSourceNotIdleKeepsFiftyMsSlices) {
  Inputs in = longSleepReady(20000);
  in.wakeSourcesIdle = false;  // a held button, a finger on the glass or no usable touch INT
  EXPECT_FALSE(idlesleep::longSleepAllowed(in));
  EXPECT_EQ(idlesleep::plan(in).ms, 50u);
}

TEST(IdleSleepPolicy, LongSleepIsCappedAtTheStatusPollWithoutADeadline) {
  const Plan p = idlesleep::plan(longSleepReady(idlesleep::kNoDeadline));
  EXPECT_EQ(p.action, Action::Sleep);
  EXPECT_EQ(p.ms, idlesleep::kStatusPollMs);
}

TEST(IdleSleepPolicy, LongSleepIsCappedWhenTheDeadlineIsFar) {
  EXPECT_EQ(idlesleep::plan(longSleepReady(600000)).ms, idlesleep::kStatusPollMs);
}

TEST(IdleSleepPolicy, LongSleepStopsAtTheRedrawMinusTheGuard) {
  const Plan p = idlesleep::plan(longSleepReady(2000));
  EXPECT_EQ(p.action, Action::Sleep);
  EXPECT_EQ(p.ms, 1000u);
}

TEST(IdleSleepPolicy, LongSleepStopsAtTheAutoSleepDeadline) {
  Inputs in = longSleepReady(idlesleep::kNoDeadline);
  in.msToAutoSleep = 700;
  EXPECT_EQ(idlesleep::plan(in).ms, 700u);
}

TEST(IdleSleepPolicy, AutoSleepFiresOnTimeNotAStatusPollLate) {
  Inputs in = longSleepReady(idlesleep::kNoDeadline);
  in.msToAutoSleep = 40;
  EXPECT_EQ(idlesleep::plan(in).ms, 40u);
}

TEST(IdleSleepPolicy, RedrawGuardDoesNotShortenTheAutoSleepStretch) {
  Inputs in = longSleepReady(idlesleep::kNoDeadline);
  in.msToAutoSleep = 1200;
  EXPECT_EQ(idlesleep::plan(in).ms, 1200u);
}

TEST(IdleSleepPolicy, DeadlineInsideTheGuardFallsBackToSlices) {
  const Plan p = idlesleep::plan(longSleepReady(1000));
  EXPECT_EQ(p.action, Action::Sleep);
  EXPECT_EQ(p.ms, 50u);
}

TEST(IdleSleepPolicy, DeadlineJustPastTheGuardAndASliceStillSleepsLong) {
  const Plan p = idlesleep::plan(longSleepReady(1000 + 51));
  EXPECT_EQ(p.ms, 51u);
}

TEST(IdleSleepPolicy, LongSleepStillNeedsTheIdleWindow) {
  Inputs in = longSleepReady(20000);
  in.idleMs = 999;
  EXPECT_EQ(idlesleep::plan(in).action, Action::Poll);
}

TEST(IdleSleepPolicy, LongSleepStillRepollsDuringDebounce) {
  Inputs in = longSleepReady(20000);
  in.debouncePending = true;
  EXPECT_EQ(idlesleep::plan(in).action, Action::Poll);
}

TEST(IdleSleepAutoSleep, DisabledTimeoutHasNoDeadline) {
  EXPECT_EQ(idlesleep::msToAutoSleep(0, 5000), idlesleep::kNoDeadline);
}

TEST(IdleSleepAutoSleep, CountsDownFromTheTimeout) { EXPECT_EQ(idlesleep::msToAutoSleep(60000, 15000), 45000u); }

TEST(IdleSleepAutoSleep, IsDueOnceTheTimeoutHasPassed) {
  EXPECT_EQ(idlesleep::msToAutoSleep(60000, 60000), 0u);
  EXPECT_EQ(idlesleep::msToAutoSleep(60000, 70000), 0u);
}

TEST(IdleSleepDeadline, UnsetClockHasNoSchedule) {
  EXPECT_EQ(idlesleep::msToNextDeadline(0, false, 0), idlesleep::kNoDeadline);
}

TEST(IdleSleepDeadline, WallMinuteEdgeCountsDownInWholeSeconds) {
  EXPECT_EQ(idlesleep::msToNextDeadline(6000 + 30, false, 0), 30000u);
  EXPECT_EQ(idlesleep::msToNextDeadline(6000 + 58, false, 0), 2000u);
  EXPECT_EQ(idlesleep::msToNextDeadline(6000 + 59, false, 0), 1000u);
}

TEST(IdleSleepDeadline, JustAfterAnEdgeKeepsTheLoopSlicing) {
  EXPECT_EQ(idlesleep::msToNextDeadline(6000, false, 0), 1000u);
  EXPECT_EQ(idlesleep::msToNextDeadline(6000 + 1, false, 0), 1000u);
  EXPECT_EQ(idlesleep::msToNextDeadline(6000 + 2, false, 0), 58000u);
}

TEST(IdleSleepDeadline, RunningPomodoroAddsItsDisplayedMinuteEdge) {
  // 100 s left: the display shows 2 min until 60 s are left, 40 s from now. The wall minute is 50 s away.
  EXPECT_EQ(idlesleep::msToNextDeadline(6010, true, 6010 + 100), 40000u);
}

TEST(IdleSleepDeadline, PhaseEndWinsWhenItComesFirst) {
  EXPECT_EQ(idlesleep::msToNextDeadline(6010, true, 6010 + 20), 20000u);
}

TEST(IdleSleepDeadline, ElapsedPhaseIsDueNow) {
  EXPECT_EQ(idlesleep::msToNextDeadline(6010, true, 6010), 0u);
  EXPECT_EQ(idlesleep::msToNextDeadline(6010, true, 6000), 0u);
}

TEST(IdleSleepDeadline, PausedPomodoroIgnoresItsEndTime) {
  EXPECT_EQ(idlesleep::msToNextDeadline(6030, false, 6040), 30000u);
}
