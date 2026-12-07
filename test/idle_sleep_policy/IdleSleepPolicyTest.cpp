#include <gtest/gtest.h>

#include "IdleSleepPolicy.h"

using idlesleep::Action;
using idlesleep::Inputs;
using idlesleep::Plan;

namespace {

Inputs idleOnAllowedScreen(uint32_t idleMs) {
  Inputs in;
  in.idleMs = idleMs;
  in.screenAllowed = true;
  return in;
}

// Raising one guard on an otherwise sleepy screen must hand the loop back to the legacy tail.
void expectLegacy(bool Inputs::*guard) {
  Inputs in = idleOnAllowedScreen(60000);
  in.*guard = true;
  EXPECT_EQ(idlesleep::plan(in).action, Action::Legacy);
}

}  // namespace

TEST(IdleSleepPolicy, FreshActivityPollsAtFullSpeed) {
  const Plan p = idlesleep::plan(idleOnAllowedScreen(0));
  EXPECT_EQ(p.action, Action::Poll);
  EXPECT_FALSE(p.lowPower);
  EXPECT_EQ(p.ms, 10u);
}

TEST(IdleSleepPolicy, DownclocksAtHalfASecondButKeepsPolling) {
  const Plan before = idlesleep::plan(idleOnAllowedScreen(499));
  EXPECT_FALSE(before.lowPower);
  const Plan at = idlesleep::plan(idleOnAllowedScreen(500));
  EXPECT_EQ(at.action, Action::Poll);
  EXPECT_TRUE(at.lowPower);
  EXPECT_EQ(at.ms, 10u);
}

TEST(IdleSleepPolicy, LightSleepsInFiftyMsSlicesFromOneSecond) {
  const Plan before = idlesleep::plan(idleOnAllowedScreen(999));
  EXPECT_EQ(before.action, Action::Poll);
  const Plan at = idlesleep::plan(idleOnAllowedScreen(1000));
  EXPECT_EQ(at.action, Action::Sleep);
  EXPECT_EQ(at.ms, 50u);
  EXPECT_FALSE(at.lowPower);  // race to sleep at the normal clock
}

TEST(IdleSleepPolicy, ScreenThatDidNotOptInKeepsTheLegacyTail) {
  Inputs in = idleOnAllowedScreen(60000);
  in.screenAllowed = false;
  EXPECT_EQ(idlesleep::plan(in).action, Action::Legacy);
}

TEST(IdleSleepPolicy, LockHeldKeepsTheCpuUp) { expectLegacy(&Inputs::lockHeld); }

TEST(IdleSleepPolicy, WifiOnKeepsTheCpuUp) { expectLegacy(&Inputs::wifiOn); }

TEST(IdleSleepPolicy, BleOnKeepsTheCpuUp) { expectLegacy(&Inputs::bleOn); }

TEST(IdleSleepPolicy, UsbPoweredKeepsTheCpuUp) { expectLegacy(&Inputs::usbPowered); }

TEST(IdleSleepPolicy, BuzzerPlayingKeepsTheCpuUp) { expectLegacy(&Inputs::buzzerPlaying); }

TEST(IdleSleepPolicy, FingerDownKeepsTheCpuUp) { expectLegacy(&Inputs::fingerDown); }

TEST(IdleSleepPolicy, SkipLoopDelayKeepsTheCpuUp) { expectLegacy(&Inputs::skipLoopDelay); }

TEST(IdleSleepPolicy, PreventAutoSleepKeepsTheCpuUp) { expectLegacy(&Inputs::preventAutoSleep); }

TEST(IdleSleepPolicy, SdWritePendingKeepsTheCpuUp) { expectLegacy(&Inputs::sdWritePending); }

TEST(IdleSleepPolicy, ExclusiveStorageKeepsTheCpuUp) { expectLegacy(&Inputs::exclusiveStorage); }

TEST(IdleSleepPolicy, HoldsCpuKeepsTheCpuUp) { expectLegacy(&Inputs::holdsCpu); }

TEST(IdleSleepPolicy, DebouncePendingRepollsFastInsteadOfSleeping) {
  Inputs in = idleOnAllowedScreen(5000);
  in.debouncePending = true;
  const Plan p = idlesleep::plan(in);
  EXPECT_EQ(p.action, Action::Poll);
  EXPECT_EQ(p.ms, 10u);
  EXPECT_FALSE(p.lowPower);
}

TEST(IdleSleepPolicy, TiltActiveStillSleepsInFiftyMsSlices) {
  Inputs in = idleOnAllowedScreen(60000);
  in.tiltActive = true;
  const Plan p = idlesleep::plan(in);
  EXPECT_EQ(p.action, Action::Sleep);
  EXPECT_EQ(p.ms, 50u);
}

TEST(IdleSleepPolicy, TiltActiveDeniesLongSleeps) {
  Inputs in = idleOnAllowedScreen(60000);
  EXPECT_TRUE(idlesleep::longSleepAllowed(in));
  in.tiltActive = true;
  EXPECT_FALSE(idlesleep::longSleepAllowed(in));
}

TEST(IdleSleepPolicy, NearDeadlineShortensTheSlice) {
  Inputs in = idleOnAllowedScreen(5000);
  in.msToDeadline = 20;
  const Plan p = idlesleep::plan(in);
  EXPECT_EQ(p.action, Action::Sleep);
  EXPECT_EQ(p.ms, 20u);
}

TEST(IdleSleepPolicy, FarDeadlineNeverLengthensTheSlice) {
  Inputs in = idleOnAllowedScreen(5000);
  in.msToDeadline = 30000;
  EXPECT_EQ(idlesleep::plan(in).ms, 50u);
}

TEST(IdleSleepPolicy, DueDeadlinePollsInsteadOfSleeping) {
  Inputs in = idleOnAllowedScreen(5000);
  in.msToDeadline = 0;
  EXPECT_EQ(idlesleep::plan(in).action, Action::Poll);
}
