#include <gtest/gtest.h>

#include "ClockHandoff.h"

using clockhandoff::NetworkTime;
using clockhandoff::Planner;
using clockhandoff::projectedEpoch;
using clockhandoff::runPass;
using clockhandoff::Step;

namespace {
constexpr uint32_t kPeriod = Planner::kPeriodMs;

// The system clock and the RTC chip. onRtcRead runs inside an RTC read, to land an SNTP sync mid-resync.
struct FakeClocks {
  int64_t system = 0;
  int64_t rtc = 0;
  bool rtcWriteFails = false;
  void (*onRtcRead)(FakeClocks&) = nullptr;

  void setSystemClock(const int64_t epoch) { system = epoch; }
  bool writeRtc(const int64_t epoch) {
    if (rtcWriteFails) return false;
    rtc = epoch;
    return true;
  }
  bool readRtc(int64_t& epoch) {
    epoch = rtc;
    if (onRtcRead) onRtcRead(*this);
    return true;
  }
};

constexpr int64_t kOldRtc = 1800000000;
constexpr int64_t kNetwork = 1800000300;  // SNTP finds the chip five minutes behind
}  // namespace

TEST(ClockHandoff, FirstPassResyncsFromRtc) {
  Planner planner;
  EXPECT_EQ(planner.next(0, 1000), Step::ResyncFromRtc);
}

TEST(ClockHandoff, RtcResyncRunsOncePerPeriod) {
  Planner planner;
  EXPECT_EQ(planner.next(0, 1000), Step::ResyncFromRtc);
  EXPECT_EQ(planner.next(0, 1000 + kPeriod - 1), Step::None);
  EXPECT_EQ(planner.next(0, 1000 + kPeriod), Step::ResyncFromRtc);
}

TEST(ClockHandoff, NewSyncIsWrittenAtOnceMidPeriod) {
  Planner planner;
  EXPECT_EQ(planner.next(0, 1000), Step::ResyncFromRtc);
  EXPECT_EQ(planner.next(1, 2000), Step::WriteNetworkTime);
  planner.written(1);
  EXPECT_EQ(planner.next(1, 3000), Step::None);
}

// The SNTP sync lands after the pass decided to resync from the RTC, so that resync may step the system
// clock back to the old chip time. The sync is still pending and is written on the next pass, from the
// snapshot SNTP recorded rather than from the system clock.
TEST(ClockHandoff, SyncLandingDuringResyncIsStillWrittenFromItsSnapshot) {
  Planner planner;
  EXPECT_EQ(planner.next(0, 1000), Step::ResyncFromRtc);
  const NetworkTime sync{1800000000, 5000000, 1};
  EXPECT_EQ(planner.next(sync.generation, 1010), Step::WriteNetworkTime);
  EXPECT_EQ(projectedEpoch(sync, 12500000), 1800000007);
}

TEST(ClockHandoff, FailedWriteKeepsTheSyncAndHoldsOffRtcResync) {
  Planner planner;
  EXPECT_EQ(planner.next(0, 1000), Step::ResyncFromRtc);
  EXPECT_EQ(planner.next(1, 2000), Step::WriteNetworkTime);  // the RTC write fails: written() not called
  EXPECT_EQ(planner.next(1, 2000 + kPeriod - 1), Step::None);
  EXPECT_EQ(planner.next(1, 2000 + kPeriod), Step::WriteNetworkTime);  // retried, never ResyncFromRtc
  EXPECT_EQ(planner.next(1, 2000 + 2 * kPeriod), Step::WriteNetworkTime);
  planner.written(1);
  EXPECT_EQ(planner.next(1, 2000 + 3 * kPeriod), Step::ResyncFromRtc);
}

TEST(ClockHandoff, NewerSyncAfterAFailedWriteIsTriedAtOnce) {
  Planner planner;
  EXPECT_EQ(planner.next(1, 1000), Step::WriteNetworkTime);  // fails
  EXPECT_EQ(planner.next(2, 1500), Step::WriteNetworkTime);
}

TEST(ClockHandoff, OlderWriteDoesNotClearANewerSync) {
  Planner planner;
  EXPECT_EQ(planner.next(1, 1000), Step::WriteNetworkTime);
  planner.written(2);
  planner.written(1);
  EXPECT_EQ(planner.next(2, 1000 + kPeriod), Step::ResyncFromRtc);

  Planner racing;
  EXPECT_EQ(racing.next(1, 1000), Step::WriteNetworkTime);
  racing.written(1);  // sync 2 arrived while 1 was being written
  EXPECT_EQ(racing.next(2, 1001), Step::WriteNetworkTime);
}

TEST(ClockHandoff, ProjectionCountsWholeSecondsAndNeverRunsBackward) {
  const NetworkTime sync{1800000000, 5000000, 1};
  EXPECT_EQ(projectedEpoch(sync, 5000000), 1800000000);
  EXPECT_EQ(projectedEpoch(sync, 5999999), 1800000000);
  EXPECT_EQ(projectedEpoch(sync, 6000000), 1800000001);
  EXPECT_EQ(projectedEpoch(sync, 1000000), 1800000000);
}

TEST(ClockHandoff, MillisWrapKeepsThePeriod) {
  Planner planner;
  EXPECT_EQ(planner.next(0, 0xFFFFFF00u), Step::ResyncFromRtc);
  EXPECT_EQ(planner.next(0, 0x00000010u), Step::None);
  EXPECT_EQ(planner.next(0, 0xFFFFFF00u + kPeriod), Step::ResyncFromRtc);
}

// SNTP corrects the system clock while a resync is reading the RTC, so the resync steps it back to the old
// chip time; then the RTC write fails. The system clock must come back to network time at once rather than
// stay on the old time until the retry, and no RTC resync may step it back while the write is pending.
TEST(ClockHandoff, FailedWriteAfterAResyncRaceStillRestoresTheSystemClock) {
  Planner planner;
  FakeClocks clocks;
  clocks.rtc = kOldRtc;
  clocks.system = kOldRtc;
  clocks.onRtcRead = [](FakeClocks& c) { c.system = kNetwork; };  // the SNTP callback lands here
  runPass(planner, NetworkTime{}, 1000, 0, clocks);
  EXPECT_EQ(clocks.system, kOldRtc);  // the race: the resync undid SNTP

  const NetworkTime sync{kNetwork, 0, 1};
  clocks.onRtcRead = nullptr;
  clocks.rtcWriteFails = true;
  runPass(planner, sync, 1010, 2000000, clocks);
  EXPECT_EQ(clocks.system, kNetwork + 2);
  EXPECT_EQ(clocks.rtc, kOldRtc);

  clocks.system = kNetwork + 30;  // time passes; nothing may pull it back to the chip
  runPass(planner, sync, 1010 + kPeriod - 1, 30000000, clocks);
  EXPECT_EQ(clocks.system, kNetwork + 30);
  EXPECT_EQ(clocks.rtc, kOldRtc);

  clocks.rtcWriteFails = false;  // the retry writes the chip
  runPass(planner, sync, 1010 + kPeriod, 60000000, clocks);
  EXPECT_EQ(clocks.rtc, kNetwork + 60);
  EXPECT_EQ(clocks.system, kNetwork + 60);

  runPass(planner, sync, 1010 + 2 * kPeriod, 120000000, clocks);  // back to the RTC resync, now correct
  EXPECT_EQ(clocks.system, kNetwork + 60);
}

TEST(ClockHandoff, SuccessfulWriteSetsBothClocks) {
  Planner planner;
  FakeClocks clocks;
  clocks.rtc = kOldRtc;
  clocks.system = kNetwork;
  runPass(planner, NetworkTime{kNetwork, 0, 1}, 1000, 5000000, clocks);
  EXPECT_EQ(clocks.rtc, kNetwork + 5);
  EXPECT_EQ(clocks.system, kNetwork + 5);
}
