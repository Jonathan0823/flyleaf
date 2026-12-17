#include <gtest/gtest.h>

#include "PrewarmPlanner.h"

using prewarm::kLookAhead;
using prewarm::kNone;
using prewarm::nextPage;

TEST(PrewarmPlanner, ForwardReadingPreparesNextPage) {
  EXPECT_EQ(nextPage(5, 4, 20, 0), 6);
  EXPECT_EQ(nextPage(5, 4, 20, 1), 7);
  EXPECT_EQ(nextPage(5, 4, 20, 4), 10);
}

TEST(PrewarmPlanner, FirstShownPageGoesForward) { EXPECT_EQ(nextPage(5, -1, 20, 0), 6); }

TEST(PrewarmPlanner, SamePageAgainGoesForward) { EXPECT_EQ(nextPage(5, 5, 20, 0), 6); }

TEST(PrewarmPlanner, BackwardReadingPreparesEarlierPages) {
  EXPECT_EQ(nextPage(5, 6, 20, 0), 4);
  EXPECT_EQ(nextPage(5, 6, 20, 2), 2);
}

TEST(PrewarmPlanner, StopsAtLookAheadLimit) {
  EXPECT_EQ(kLookAhead, 5);
  EXPECT_EQ(nextPage(5, 4, 50, 5), kNone);
  EXPECT_EQ(nextPage(30, 31, 50, 5), kNone);
  EXPECT_EQ(nextPage(5, 4, 50, 9), kNone);
}

TEST(PrewarmPlanner, JumpToPageZeroGoesForward) {
  EXPECT_EQ(nextPage(0, 12, 20, 0), 1);
  EXPECT_EQ(nextPage(0, 12, 20, 3), 4);
}

TEST(PrewarmPlanner, BackwardStopsAtFirstPage) {
  EXPECT_EQ(nextPage(2, 3, 20, 0), 1);
  EXPECT_EQ(nextPage(2, 3, 20, 1), 0);
  EXPECT_EQ(nextPage(2, 3, 20, 2), kNone);
  EXPECT_EQ(nextPage(1, 2, 20, 1), kNone);
}

TEST(PrewarmPlanner, ForwardStopsAtLastPage) {
  EXPECT_EQ(nextPage(17, 16, 20, 0), 18);
  EXPECT_EQ(nextPage(17, 16, 20, 1), 19);
  EXPECT_EQ(nextPage(17, 16, 20, 2), kNone);
  EXPECT_EQ(nextPage(19, 18, 20, 0), kNone);
}

TEST(PrewarmPlanner, SinglePageSectionHasNothingToPrepare) {
  EXPECT_EQ(nextPage(0, -1, 1, 0), kNone);
  EXPECT_EQ(nextPage(0, 0, 1, 0), kNone);
}

TEST(PrewarmPlanner, TurningBackIntoPreviousSectionGoesBackward) {
  EXPECT_EQ(nextPage(19, prewarm::kFromNextSection, 20, 0), 18);
  EXPECT_EQ(nextPage(19, prewarm::kFromNextSection, 20, 2), 16);
}

TEST(PrewarmPlanner, InvalidInputsReturnNone) {
  EXPECT_EQ(nextPage(-1, -1, 10, 0), kNone);
  EXPECT_EQ(nextPage(10, 9, 10, 0), kNone);
  EXPECT_EQ(nextPage(3, 2, 0, 0), kNone);
}
