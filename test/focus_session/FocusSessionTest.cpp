#include <gtest/gtest.h>

#include <algorithm>
#include <cstdint>
#include <vector>

#include "FocusSession.h"

namespace {

constexpr int64_t kT0 = 1'700'000'000;
constexpr int64_t kWork = 25 * 60;
constexpr int64_t kBreak = 5 * 60;

using Event = FocusSession::Event;
using Phase = FocusSession::Phase;
using Status = FocusSession::Status;

TEST(FocusSession, UsesOnlyBoundedScalarState) { EXPECT_LE(sizeof(FocusSession), 48u); }

TEST(FocusSession, StartsIdle) {
  FocusSession s;
  EXPECT_EQ(s.phase(), Phase::Idle);
  EXPECT_EQ(s.remainingSeconds(kT0), 0);
  EXPECT_EQ(s.advance(kT0).event, Event::None);
}

TEST(FocusSession, StartWorkRunsForConfiguredLength) {
  FocusSession s;
  s.startWork(kT0);
  EXPECT_EQ(s.phase(), Phase::Work);
  EXPECT_EQ(s.status(), Status::Running);
  EXPECT_EQ(s.remainingSeconds(kT0), kWork);
  EXPECT_EQ(s.endTime(), kT0 + kWork);
  EXPECT_EQ(s.remainingSeconds(kT0 + 60), kWork - 60);
}

TEST(FocusSession, WorkEndsExactlyOnceOnTime) {
  FocusSession s;
  s.startWork(kT0);

  EXPECT_EQ(s.advance(kT0 + kWork - 1).event, Event::None);
  EXPECT_EQ(s.status(), Status::Running);

  const auto result = s.advance(kT0 + kWork);
  EXPECT_EQ(result.event, Event::WorkEnded);
  EXPECT_FALSE(result.late);
  EXPECT_EQ(s.status(), Status::AwaitingNext);
  EXPECT_EQ(s.completedWork(), 1);

  EXPECT_EQ(s.advance(kT0 + kWork + 1).event, Event::None);
  EXPECT_EQ(s.advance(kT0 + kWork + 1000).event, Event::None);
}

TEST(FocusSession, BreakWaitsForStartNext) {
  FocusSession s;
  s.startWork(kT0);
  s.advance(kT0 + kWork);

  EXPECT_EQ(s.phase(), Phase::Work);
  EXPECT_EQ(s.status(), Status::AwaitingNext);
  EXPECT_EQ(s.endTime(), kT0 + kWork);  // when it ended
  EXPECT_EQ(s.advance(kT0 + kWork + 10000).event, Event::None);
  EXPECT_EQ(s.phase(), Phase::Work);

  const int64_t t = kT0 + kWork + 20;
  s.startNext(t);
  EXPECT_EQ(s.phase(), Phase::Break);
  EXPECT_EQ(s.status(), Status::Running);
  EXPECT_EQ(s.remainingSeconds(t), kBreak);

  const auto result = s.advance(t + kBreak);
  EXPECT_EQ(result.event, Event::BreakEnded);
  EXPECT_FALSE(result.late);
  EXPECT_EQ(s.status(), Status::AwaitingNext);

  s.startNext(t + kBreak + 5);
  EXPECT_EQ(s.phase(), Phase::Work);
  EXPECT_EQ(s.status(), Status::Running);
}

TEST(FocusSession, StartNextDoesNothingUnlessAwaiting) {
  FocusSession s;
  s.startNext(kT0);
  EXPECT_EQ(s.phase(), Phase::Idle);
  s.startWork(kT0);
  s.startNext(kT0 + 10);
  EXPECT_EQ(s.phase(), Phase::Work);
  EXPECT_EQ(s.remainingSeconds(kT0 + 10), kWork - 10);
}

TEST(FocusSession, PauseFreezesRemainingTimeAndResumeContinues) {
  FocusSession s;
  s.startWork(kT0);
  s.pause(kT0 + 600);
  EXPECT_EQ(s.status(), Status::Paused);
  EXPECT_EQ(s.remainingSeconds(kT0 + 600), kWork - 600);
  EXPECT_EQ(s.remainingSeconds(kT0 + 600 + 100000), kWork - 600);
  EXPECT_EQ(s.advance(kT0 + 600 + 100000).event, Event::None);
  EXPECT_EQ(s.status(), Status::Paused);

  const int64_t resumeAt = kT0 + 100600;
  s.resume(resumeAt);
  EXPECT_EQ(s.status(), Status::Running);
  EXPECT_EQ(s.remainingSeconds(resumeAt), kWork - 600);
  EXPECT_EQ(s.endTime(), resumeAt + kWork - 600);
  EXPECT_EQ(s.advance(resumeAt + kWork - 601).event, Event::None);
  EXPECT_EQ(s.advance(resumeAt + kWork - 600).event, Event::WorkEnded);
}

TEST(FocusSession, PauseAndResumeIgnoredInOtherStatuses) {
  FocusSession s;
  s.pause(kT0);
  s.resume(kT0);
  EXPECT_EQ(s.phase(), Phase::Idle);
  s.startWork(kT0);
  s.resume(kT0 + 5);  // not paused
  EXPECT_EQ(s.endTime(), kT0 + kWork);
}

TEST(FocusSession, SkipEndsPhaseWithoutCue) {
  FocusSession s;
  s.startWork(kT0);
  const auto result = s.skip(kT0 + 100);
  EXPECT_EQ(result.event, Event::WorkEnded);
  EXPECT_TRUE(result.late);  // documented: a skip never cues
  EXPECT_EQ(s.status(), Status::AwaitingNext);
  EXPECT_EQ(s.endTime(), kT0 + 100);
  EXPECT_EQ(s.advance(kT0 + 200).event, Event::None);

  s.startNext(kT0 + 200);
  s.pause(kT0 + 210);
  const auto skipBreak = s.skip(kT0 + 220);
  EXPECT_EQ(skipBreak.event, Event::BreakEnded);
  EXPECT_TRUE(skipBreak.late);
  EXPECT_EQ(s.status(), Status::AwaitingNext);

  EXPECT_EQ(s.skip(kT0 + 230).event, Event::None);  // nothing to skip
}

TEST(FocusSession, StopReturnsToIdleFromEveryStatus) {
  FocusSession s;
  s.stop();
  EXPECT_EQ(s.phase(), Phase::Idle);

  s.startWork(kT0);
  s.stop();
  EXPECT_EQ(s.phase(), Phase::Idle);

  s.startWork(kT0);
  s.pause(kT0 + 1);
  s.stop();
  EXPECT_EQ(s.phase(), Phase::Idle);

  s.startWork(kT0);
  s.advance(kT0 + kWork);
  s.stop();
  EXPECT_EQ(s.phase(), Phase::Idle);
  EXPECT_EQ(s.completedWork(), 0);
  EXPECT_EQ(s.remainingSeconds(kT0 + kWork), 0);
}

TEST(FocusSession, LateEventAfterLongGapIsReportedOnceWithoutCue) {
  FocusSession s;
  s.startWork(kT0);

  const auto result = s.advance(kT0 + kWork + 3600);
  EXPECT_EQ(result.event, Event::WorkEnded);
  EXPECT_TRUE(result.late);
  EXPECT_EQ(s.endTime(), kT0 + kWork);  // "ended at" stays the real end
  EXPECT_EQ(s.advance(kT0 + kWork + 3601).event, Event::None);
}

TEST(FocusSession, GraceBoundaryIsSixtySeconds) {
  FocusSession a;
  a.startWork(kT0);
  EXPECT_FALSE(a.advance(kT0 + kWork + 60).late);

  FocusSession b;
  b.startWork(kT0);
  EXPECT_TRUE(b.advance(kT0 + kWork + 61).late);
}

TEST(FocusSession, SerialiseRoundTripMidPhaseBehavesIdentically) {
  FocusSession s;
  s.startWork(kT0);
  uint8_t buf[FocusSession::kRecordSize];
  s.serialise(buf);

  FocusSession r;
  ASSERT_TRUE(r.restore(buf, sizeof(buf)));
  EXPECT_EQ(r.phase(), Phase::Work);
  EXPECT_EQ(r.status(), Status::Running);
  EXPECT_EQ(r.endTime(), s.endTime());
  EXPECT_EQ(r.remainingSeconds(kT0 + 100), s.remainingSeconds(kT0 + 100));
  EXPECT_EQ(r.advance(kT0 + kWork).event, Event::WorkEnded);
}

TEST(FocusSession, RestoreThenAdvanceAfterSleepingThroughEndIsLateAndKeepsRealEndTime) {
  FocusSession s;
  s.startWork(kT0);
  uint8_t buf[FocusSession::kRecordSize];
  s.serialise(buf);

  FocusSession r;
  ASSERT_TRUE(r.restore(buf, sizeof(buf)));
  const auto result = r.advance(kT0 + kWork + 1800);
  EXPECT_EQ(result.event, Event::WorkEnded);
  EXPECT_TRUE(result.late);
  EXPECT_EQ(r.status(), Status::AwaitingNext);
  EXPECT_EQ(r.endTime(), kT0 + kWork);
  EXPECT_EQ(r.advance(kT0 + kWork + 1801).event, Event::None);
}

TEST(FocusSession, SerialiseRoundTripWhilePausedStaysPaused) {
  FocusSession s;
  s.startWork(kT0);
  s.pause(kT0 + 300);
  uint8_t buf[FocusSession::kRecordSize];
  s.serialise(buf);

  FocusSession r;
  ASSERT_TRUE(r.restore(buf, sizeof(buf)));
  EXPECT_EQ(r.status(), Status::Paused);
  EXPECT_EQ(r.remainingSeconds(kT0 + 99999), kWork - 300);
  EXPECT_EQ(r.advance(kT0 + 99999).event, Event::None);
  r.resume(kT0 + 99999);
  EXPECT_EQ(r.endTime(), kT0 + 99999 + kWork - 300);
}

TEST(FocusSession, SerialiseRoundTripKeepsAwaitingAndCounts) {
  FocusSession s;
  s.startWork(kT0);
  s.advance(kT0 + kWork);
  uint8_t buf[FocusSession::kRecordSize];
  s.serialise(buf);

  FocusSession r;
  ASSERT_TRUE(r.restore(buf, sizeof(buf)));
  EXPECT_EQ(r.status(), Status::AwaitingNext);
  EXPECT_EQ(r.endTime(), kT0 + kWork);
  EXPECT_EQ(r.completedWork(), 1);
}

TEST(FocusSession, RestoreRejectsUnknownVersionAndCorruption) {
  FocusSession s;
  s.startWork(kT0);
  uint8_t buf[FocusSession::kRecordSize];
  s.serialise(buf);

  uint8_t badVersion[FocusSession::kRecordSize];
  std::copy(buf, buf + sizeof(buf), badVersion);
  badVersion[0] = 0xFF;
  FocusSession a;
  a.startWork(kT0);
  EXPECT_FALSE(a.restore(badVersion, sizeof(badVersion)));
  EXPECT_EQ(a.phase(), Phase::Idle);

  uint8_t corrupt[FocusSession::kRecordSize];
  std::copy(buf, buf + sizeof(buf), corrupt);
  corrupt[12] ^= 0x5A;
  FocusSession b;
  EXPECT_FALSE(b.restore(corrupt, sizeof(corrupt)));
  EXPECT_EQ(b.phase(), Phase::Idle);

  FocusSession c;
  EXPECT_FALSE(c.restore(buf, sizeof(buf) - 1));
  EXPECT_FALSE(c.restore(nullptr, 0));
  EXPECT_EQ(c.phase(), Phase::Idle);
}

TEST(FocusSession, ClockJumpingBackwardsNeverExceedsPhaseLengthOrGoesNegative) {
  FocusSession s;
  s.startWork(kT0);
  const int64_t earlier = kT0 - 7 * 24 * 3600;
  EXPECT_EQ(s.remainingSeconds(earlier), kWork);
  EXPECT_EQ(s.advance(earlier).event, Event::None);
  EXPECT_LE(s.remainingSeconds(earlier), kWork);
  EXPECT_EQ(s.endTime(), earlier + kWork);  // re-anchored
  EXPECT_GE(s.remainingSeconds(earlier + kWork + 5000), 0);

  FocusSession p;
  p.startWork(kT0);
  p.pause(kT0 + 100);
  EXPECT_EQ(p.remainingSeconds(earlier), kWork - 100);
}

TEST(FocusSession, PauseAfterBackwardsJumpStaysWithinLength) {
  FocusSession s;
  s.startWork(kT0);
  s.pause(kT0 - 100000);
  EXPECT_EQ(s.remainingSeconds(kT0), kWork);
}

TEST(FocusSession, LengthsAreClamped) {
  FocusSession s;
  s.setLengths(0, 0);
  EXPECT_EQ(s.workMinutes(), 1);
  EXPECT_EQ(s.breakMinutes(), 1);
  s.setLengths(5000, 5000);
  EXPECT_EQ(s.workMinutes(), 120);
  EXPECT_EQ(s.breakMinutes(), 60);
  s.setLengths(50, 10);
  s.startWork(kT0);
  EXPECT_EQ(s.remainingSeconds(kT0), 50 * 60);
}

TEST(FocusSession, ChangingLengthsDoesNotAffectRunningPhase) {
  FocusSession s;
  s.startWork(kT0);
  s.setLengths(60, 15);
  EXPECT_EQ(s.remainingSeconds(kT0), kWork);
  s.advance(kT0 + kWork);
  s.startNext(kT0 + kWork);
  EXPECT_EQ(s.remainingSeconds(kT0 + kWork), 15 * 60);
}

TEST(FocusSession, BlocksSleepOnlyWhileRunning) {
  FocusSession s;
  EXPECT_FALSE(s.isRunning());
  s.startWork(kT0);
  EXPECT_TRUE(s.isRunning());
  s.pause(kT0 + 1);
  EXPECT_FALSE(s.isRunning());
  s.resume(kT0 + 2);
  EXPECT_TRUE(s.isRunning());
  s.advance(kT0 + kWork + 2);
  EXPECT_FALSE(s.isRunning());
}

TEST(FocusSession, FullCycleCountsCompletedWorkAndStopResetsIt) {
  FocusSession s;
  int64_t t = kT0;
  s.startWork(t);
  for (int cycle = 1; cycle <= 3; cycle++) {
    t += kWork;
    EXPECT_EQ(s.advance(t).event, Event::WorkEnded);
    EXPECT_EQ(s.completedWork(), cycle);
    EXPECT_EQ(s.advance(t + 5000).event, Event::None);  // gated until start next
    s.startNext(t + 5000);
    t += 5000;
    EXPECT_EQ(s.phase(), Phase::Break);
    t += kBreak;
    EXPECT_EQ(s.advance(t).event, Event::BreakEnded);
    EXPECT_EQ(s.completedWork(), cycle);  // breaks do not count
    EXPECT_EQ(s.advance(t + 5000).event, Event::None);
    EXPECT_EQ(s.phase(), Phase::Break);
    EXPECT_EQ(s.status(), Status::AwaitingNext);
    s.startNext(t + 5000);
    t += 5000;
    EXPECT_EQ(s.phase(), Phase::Work);
    EXPECT_EQ(s.status(), Status::Running);
  }
  s.stop();
  EXPECT_EQ(s.completedWork(), 0);
  s.startWork(t);
  EXPECT_EQ(s.completedWork(), 0);
}

TEST(FocusSession, SkippedWorkPhaseCountsAsCompletedAndGatesNext) {
  FocusSession s;
  s.startWork(kT0);
  EXPECT_TRUE(s.skip(kT0 + 10).late);
  EXPECT_EQ(s.completedWork(), 1);
  EXPECT_EQ(s.advance(kT0 + 99999).event, Event::None);
  EXPECT_EQ(s.status(), Status::AwaitingNext);
  s.startNext(kT0 + 20);
  EXPECT_EQ(s.phase(), Phase::Break);
  EXPECT_EQ(s.remainingSeconds(kT0 + 20), kBreak);
}

TEST(FocusSession, EventSequenceIsDeterministic) {
  auto run = [] {
    FocusSession s;
    std::vector<int> sequence;
    s.startWork(kT0);
    for (int64_t t = kT0; t < kT0 + kWork + 120; t += 7) {
      const auto e = s.advance(t);
      sequence.push_back(static_cast<int>(e.event) * 2 + (e.late ? 1 : 0));
    }
    s.startNext(kT0 + kWork + 120);
    sequence.push_back(static_cast<int>(s.advance(kT0 + kWork + 120 + kBreak).event));
    return sequence;
  };
  EXPECT_EQ(run(), run());
}

}  // namespace
