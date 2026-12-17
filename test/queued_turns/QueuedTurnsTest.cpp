#include <gtest/gtest.h>

#include "activities/reader/QueuedTurns.h"

TEST(QueuedTurns, PressesAccumulateAndClampAtFourEitherWay) {
  int8_t pending = 0;
  for (int i = 0; i < 10; ++i) pending = queueTurn(pending, true);
  EXPECT_EQ(pending, 4);
  pending = 0;
  for (int i = 0; i < 10; ++i) pending = queueTurn(pending, false);
  EXPECT_EQ(pending, -4);
}

TEST(QueuedTurns, OppositePressCancelsOneQueuedPress) {
  int8_t pending = queueTurn(queueTurn(queueTurn(0, true), true), true);
  EXPECT_EQ(pending, 3);
  pending = queueTurn(pending, false);
  EXPECT_EQ(pending, 2);
  EXPECT_EQ(queueTurn(0, false), -1);
  EXPECT_EQ(queueTurn(-1, true), 0);
}

TEST(QueuedTurns, AllTurnsApplyNowWhenChapterIsComplete) {
  const auto turns = splitQueuedForwardTurns(4, false, 0, 2);
  EXPECT_EQ(turns.now, 4);
  EXPECT_EQ(turns.held, 0);
}

TEST(QueuedTurns, BuildingChapterAllowsOneTurnPastBuiltPages) {
  // Pages 0..4 built, on page 2: two built pages ahead plus one step onto the first unbuilt page.
  const auto turns = splitQueuedForwardTurns(4, true, 2, 5);
  EXPECT_EQ(turns.now, 3);
  EXPECT_EQ(turns.held, 1);
}

TEST(QueuedTurns, BuildingChapterOnLastBuiltPageAllowsSingleTurn) {
  const auto turns = splitQueuedForwardTurns(3, true, 4, 5);
  EXPECT_EQ(turns.now, 1);
  EXPECT_EQ(turns.held, 2);
}

TEST(QueuedTurns, BuildingChapterWithFewQueuedHoldsNothing) {
  const auto turns = splitQueuedForwardTurns(2, true, 0, 10);
  EXPECT_EQ(turns.now, 2);
  EXPECT_EQ(turns.held, 0);
}

TEST(QueuedTurns, CarriesEverythingWhenPassUsedAllItWasGiven) {
  EXPECT_EQ(queuedTurnsToCarry(0, 2, false), 2);
  EXPECT_EQ(queuedTurnsToCarry(0, 0, false), 0);
}

TEST(QueuedTurns, CarriesUnappliedWhenPassLeftTheChapter) {
  EXPECT_EQ(queuedTurnsToCarry(2, 1, true), 3);
}

TEST(QueuedTurns, DropsQueueBehindAFailedTurn) {
  EXPECT_EQ(queuedTurnsToCarry(3, 1, false), 0);
}

TEST(QueuedTurns, WaitsOneSecondForNextChapter) {
  EXPECT_TRUE(queuedTurnsAwaitSection(0));
  EXPECT_TRUE(queuedTurnsAwaitSection(kQueuedTurnsSectionWaitMs - 1));
  EXPECT_FALSE(queuedTurnsAwaitSection(kQueuedTurnsSectionWaitMs));
}

TEST(QueuedTurns, LoadedSectionAppliesTheQueue) {
  int8_t pending = 3;
  int seen = 0;
  const auto pass = drainQueuedTurns(pending, true, 5000, [&](int8_t p) -> int8_t {
    seen = p;
    return 1;
  });
  EXPECT_EQ(pass, QueuedTurnsPass::Done);
  EXPECT_EQ(seen, 3);
  EXPECT_EQ(pending, 1);
}

TEST(QueuedTurns, MissingSectionKeepsQueueAndReadsInputWithinTheWait) {
  int8_t pending = 2;
  bool called = false;
  const auto pass = drainQueuedTurns(pending, false, 100, [&](int8_t p) -> int8_t {
    called = true;
    return p;
  });
  EXPECT_EQ(pass, QueuedTurnsPass::ReadInput);
  EXPECT_FALSE(called);
  EXPECT_EQ(pending, 2);
}

TEST(QueuedTurns, MissingSectionDropsQueueAfterTheWait) {
  int8_t pending = -2;
  bool called = false;
  const auto pass = drainQueuedTurns(pending, false, kQueuedTurnsSectionWaitMs, [&](int8_t p) -> int8_t {
    called = true;
    return p;
  });
  EXPECT_EQ(pass, QueuedTurnsPass::Done);
  EXPECT_FALSE(called);
  EXPECT_EQ(pending, 0);
}
