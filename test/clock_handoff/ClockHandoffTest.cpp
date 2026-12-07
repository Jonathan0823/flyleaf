#include <gtest/gtest.h>

#include "ClockHandoff.h"

using clockhandoff::NetworkTime;
using clockhandoff::Planner;
using clockhandoff::projectedEpoch;
using clockhandoff::Step;

namespace {
constexpr uint32_t kPeriod = Planner::kPeriodMs;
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
