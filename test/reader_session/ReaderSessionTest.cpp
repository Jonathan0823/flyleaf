#include <gtest/gtest.h>

#include "ReaderSession.h"

namespace {

TEST(ReaderSession, UsesOnlyBoundedScalarState) { EXPECT_LE(sizeof(ReaderSession), 96u); }

void anchor(ReaderSession& session, uint32_t ms, int64_t epoch, int progress) {
  session.onRenderComplete(ms, epoch, progress);
}

void turnAndRender(ReaderSession& session, bool forward, bool succeeded, uint32_t ms, int64_t epoch, int progress) {
  session.noteTurn(forward, succeeded);
  session.onRenderComplete(ms, epoch, progress);
}

TEST(ReaderSession, IgnoresDwellsUnderTwoSeconds) {
  ReaderSession session;
  anchor(session, 1000, 100, 1000);
  turnAndRender(session, true, true, 2999, 102, 1100);

  EXPECT_EQ(session.durationSeconds(), 0u);
  EXPECT_FALSE(session.isEmitWorthy());
}

TEST(ReaderSession, AccumulatesSuccessfulForwardDwellsAndCompactsEndTime) {
  ReaderSession session;
  anchor(session, 1000, 100, 1000);
  turnAndRender(session, true, true, 6000, 105, 1100);
  turnAndRender(session, true, true, 13000, 112, 1200);

  EXPECT_EQ(session.startTime(), 100);
  EXPECT_EQ(session.durationSeconds(), 12u);
  EXPECT_EQ(session.endTime(), 112);
  EXPECT_EQ(session.endTime(), session.startTime() + session.durationSeconds());
  EXPECT_EQ(session.startProgressBp(), 1000);
  EXPECT_EQ(session.endProgressBp(), 1200);
  EXPECT_TRUE(session.isEmitWorthy());
}

TEST(ReaderSession, ExcludesBackwardSkipAndFailedTurns) {
  ReaderSession session;
  anchor(session, 1000, 100, 1000);
  turnAndRender(session, false, true, 11000, 110, 900);
  turnAndRender(session, true, false, 21000, 120, 1100);
  session.noteTurn(false, false);  // owner uses this signal for skips
  session.onRenderComplete(31000, 130, 2000);

  EXPECT_EQ(session.durationSeconds(), 0u);
}

TEST(ReaderSession, CapsOneDwellAtThirtyMinutes) {
  ReaderSession session;
  anchor(session, 1000, 100, 1000);
  turnAndRender(session, true, true, 3601000, 3700, 2000);

  EXPECT_EQ(session.durationSeconds(), 1800u);
  EXPECT_EQ(session.endTime(), 1900);
}

TEST(ReaderSession, KeepsFirstEpochAndProgressAcrossContributions) {
  ReaderSession session;
  anchor(session, 1000, 1000, 3000);
  turnAndRender(session, true, true, 5000, 1004, 3100);
  turnAndRender(session, true, true, 11000, 1010, 3300);

  EXPECT_EQ(session.startTime(), 1000);
  EXPECT_EQ(session.startProgressBp(), 3000);
  EXPECT_EQ(session.endProgressBp(), 3300);
  EXPECT_EQ(session.durationSeconds(), 10u);
}

TEST(ReaderSession, ClampsProgressRangeAndMonotonicEnd) {
  ReaderSession session;
  anchor(session, 1000, 100, -50);
  turnAndRender(session, true, true, 7000, 106, 12000);
  turnAndRender(session, true, true, 13000, 112, 5000);

  EXPECT_EQ(session.startProgressBp(), 0);
  EXPECT_EQ(session.endProgressBp(), 10000);
}

TEST(ReaderSession, RequiresTenSecondsAndTrustedStart) {
  ReaderSession session;
  anchor(session, 1000, 0, 1000);
  turnAndRender(session, true, true, 11000, 10, 1100);
  EXPECT_EQ(session.durationSeconds(), 0u);

  turnAndRender(session, true, true, 20000, 19, 1200);
  EXPECT_EQ(session.durationSeconds(), 9u);
  EXPECT_FALSE(session.isEmitWorthy());

  turnAndRender(session, true, true, 22000, 21, 1300);
  EXPECT_EQ(session.durationSeconds(), 11u);
  EXPECT_TRUE(session.isEmitWorthy());
  EXPECT_GT(session.endTime(), session.startTime());
}

TEST(ReaderSession, ResetClearsSummaryAnchorAndPendingTurn) {
  ReaderSession session;
  anchor(session, 1000, 100, 1000);
  session.noteTurn(true, true);
  session.reset();
  session.onRenderComplete(12000, 111, 2000);

  EXPECT_EQ(session.startTime(), 0);
  EXPECT_EQ(session.durationSeconds(), 0u);
  EXPECT_EQ(session.startProgressBp(), 0);
  EXPECT_EQ(session.endProgressBp(), 0);
  EXPECT_FALSE(session.isEmitWorthy());
}

TEST(ReaderSession, MonotonicElapsedHandlesMillisWrap) {
  ReaderSession session;
  anchor(session, 0xfffffc18u, 100, 1000);
  turnAndRender(session, true, true, 4000u, 105, 1100);

  EXPECT_EQ(session.durationSeconds(), 5u);
}

// --- Reading Session record (issue #59) ---

TEST(ReaderSessionRecord, CountsDwellAndPagesFromAnySuccessfulTurn) {
  ReaderSession s;
  anchor(s, 0, 1000, 500);
  turnAndRender(s, true, true, 30000, 1030, 600);
  turnAndRender(s, false, true, 50000, 1050, 550);  // going back still counts as reading
  turnAndRender(s, true, false, 70000, 1070, 550);  // a failed turn does not
  s.endSession(70000);
  EXPECT_EQ(s.recordStart(), 1000);
  EXPECT_EQ(s.recordSeconds(), 70u);  // the failed turn is not a turn: the wait after the last one is the tail
  EXPECT_EQ(s.recordPages(), 1u);     // forward turns only
  EXPECT_EQ(s.recordStartBp(), 500);
  EXPECT_EQ(s.recordEndBp(), 550);
  EXPECT_EQ(s.recordEnd(), 1070);
}

TEST(ReaderSessionRecord, CarriedMillisecondsAddToTheDurationButNotToTheEndTime) {
  ReaderSession s;
  anchor(s, 0, 1000, 0);
  turnAndRender(s, true, true, 60900, 1061, 100);  // 900 ms carried past the whole seconds
  s.endSession(61000);
  EXPECT_EQ(s.recordSeconds(), 61u);
  EXPECT_EQ(s.recordEnd(), 1061);  // still the current second
}

TEST(ReaderSessionRecord, RendersThatAreNotPageTurnsDoNotMoveTheIdleAnchor) {
  ReaderSession s;
  anchor(s, 0, 1000, 0);
  anchor(s, 100000, 1100, 0);  // a menu closed, the page was only re-rendered
  anchor(s, 200000, 1200, 0);
  turnAndRender(s, true, true, 250000, 1250, 100);
  s.endSession(250000);
  EXPECT_EQ(s.recordSeconds(), 250u);
  EXPECT_EQ(s.recordEnd(), 1250);
}

TEST(ReaderSessionRecord, TailRunsFromTheLastTurnNotTheLastRender) {
  ReaderSession s;
  anchor(s, 0, 1000, 0);
  turnAndRender(s, true, true, 40000, 1040, 100);
  anchor(s, 100000, 1100, 100);  // relayout
  s.endSession(100000 + 400000);
  EXPECT_EQ(s.recordSeconds(), 340u);  // 40 s to the turn, then capped at 300 s
  EXPECT_EQ(s.recordEnd(), 1340);
}

TEST(ReaderSessionRecord, FinishedOnlyWhenTheSessionReachedTheEnd) {
  ReaderSession moved;
  anchor(moved, 0, 1000, 9000);
  turnAndRender(moved, true, true, 70000, 1070, 10000);
  moved.endSession(70000);
  EXPECT_TRUE(moved.finishedBook(true));
  EXPECT_FALSE(moved.finishedBook(false));

  ReaderSession reopened;  // the book already sat at its end
  anchor(reopened, 0, 1000, 10000);
  reopened.endSession(90000);
  EXPECT_FALSE(reopened.finishedBook(true));
}

TEST(ReaderSessionRecord, IdleCutOffIsFiveMinutesPerGap) {
  ReaderSession s;
  anchor(s, 0, 1000, 0);
  turnAndRender(s, true, true, 3600000, 4600, 100);  // an hour before the next turn
  s.endSession(3600000);
  EXPECT_EQ(s.recordSeconds(), 300u);
}

TEST(ReaderSessionRecord, TailAfterTheLastRenderCountsUpToFiveMinutes) {
  ReaderSession s;
  anchor(s, 0, 1000, 0);
  turnAndRender(s, true, true, 40000, 1040, 100);
  s.endSession(40000 + 120000);
  EXPECT_EQ(s.recordSeconds(), 160u);
  EXPECT_EQ(s.recordEnd(), 1160);
}

TEST(ReaderSessionRecord, SleepAfterALongIdleOnlyKeepsFiveMinutes) {
  ReaderSession s;
  anchor(s, 0, 1000, 0);
  turnAndRender(s, true, true, 40000, 1040, 100);
  s.endSession(40000 + 3600000);  // the device slept an hour later
  EXPECT_EQ(s.recordSeconds(), 340u);
  EXPECT_EQ(s.recordEnd(), 1340);
  EXPECT_TRUE(s.isRecordWorthy());
}

TEST(ReaderSessionRecord, UnderOneMinuteIsNotWorthRecording) {
  ReaderSession s;
  anchor(s, 0, 1000, 0);
  turnAndRender(s, true, true, 20000, 1020, 100);
  s.endSession(20000 + 39000);
  EXPECT_EQ(s.recordSeconds(), 59u);
  EXPECT_FALSE(s.isRecordWorthy());
}

TEST(ReaderSessionRecord, ExactlyOneMinuteIsRecorded) {
  ReaderSession s;
  anchor(s, 0, 1000, 0);
  s.endSession(60000);
  EXPECT_EQ(s.recordSeconds(), 60u);
  EXPECT_TRUE(s.isRecordWorthy());
}

TEST(ReaderSessionRecord, EndingTwiceAddsNothing) {
  ReaderSession s;
  anchor(s, 0, 1000, 0);
  s.endSession(100000);
  s.endSession(200000);
  EXPECT_EQ(s.recordSeconds(), 100u);
}

TEST(ReaderSessionRecord, NothingWithoutAFirstRenderOrClock) {
  ReaderSession never;
  never.endSession(500000);
  EXPECT_FALSE(never.isRecordWorthy());

  ReaderSession noClock;
  anchor(noClock, 0, 0, 0);
  noClock.endSession(500000);
  EXPECT_FALSE(noClock.isRecordWorthy());
}

TEST(ReaderSessionRecord, AClockSetAfterTheFirstPageStartsTheRecordThere) {
  ReaderSession s;
  anchor(s, 0, 0, 0);                                    // opened before the clock was valid
  turnAndRender(s, true, true, 10000, 5000000000, 100);  // the clock is valid now: this turn anchors the record
  turnAndRender(s, true, true, 50000, 5000000040, 200);
  s.endSession(50000);
  EXPECT_EQ(s.recordStart(), 5000000000);
  EXPECT_EQ(s.recordSeconds(), 40u);
  EXPECT_EQ(s.recordPages(), 1u);
}

TEST(ReaderSessionRecord, SubSecondGapsAddUpInsteadOfEachRoundingDown) {
  ReaderSession s;
  anchor(s, 0, 1000, 0);
  for (uint32_t i = 1; i <= 10; ++i) turnAndRender(s, true, true, i * 900, 1000 + i, 100);
  s.endSession(9000);
  EXPECT_EQ(s.recordSeconds(), 9u);  // ten gaps of 0.9 s, not ten times zero
}

TEST(ReaderSessionRecord, ResetStartsAFreshRecord) {
  ReaderSession s;
  anchor(s, 0, 1000, 0);
  turnAndRender(s, true, true, 90000, 1090, 100);
  s.endSession(90000);
  s.reset();
  EXPECT_EQ(s.recordSeconds(), 0u);
  EXPECT_EQ(s.recordPages(), 0u);
  EXPECT_FALSE(s.isRecordWorthy());
}

TEST(ReaderSessionRecord, DoesNotChangeThePluginEventSummary) {
  ReaderSession s;
  anchor(s, 1000, 100, 1000);
  turnAndRender(s, true, true, 13000, 112, 1200);
  s.endSession(313000);
  EXPECT_EQ(s.durationSeconds(), 12u);
  EXPECT_EQ(s.endTime(), 112);
}

}  // namespace
