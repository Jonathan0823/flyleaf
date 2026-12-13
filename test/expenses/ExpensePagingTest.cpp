#include <gtest/gtest.h>

#include "ExpensePaging.h"

using namespace expenses;

TEST(ExpensePaging, AListThatFitsHasOnePageAndNoLine) {
  const ExpensePage p = pageAt(5, 6, 0);
  EXPECT_EQ(p.first, 0);
  EXPECT_EQ(p.shown, 5);
  EXPECT_FALSE(p.paged);
  EXPECT_FALSE(showsPosition(p));
}

TEST(ExpensePaging, ALongListGivesOneLineToThePagingLine) {
  EXPECT_EQ(rowsPerPage(14, 7), 6);
  const ExpensePage p = pageAt(14, 7, 0);
  EXPECT_EQ(p.shown, 6);
  EXPECT_TRUE(p.paged);
  EXPECT_FALSE(showsPosition(p));  // the first page says "+8 more"
}

TEST(ExpensePaging, TheLastPageIsShortAndDoesNotOverlap) {
  const ExpensePage last = pageAt(14, 7, 12);
  EXPECT_EQ(last.first, 12);
  EXPECT_EQ(last.shown, 2);  // "13-14 of 14"
  EXPECT_TRUE(showsPosition(last));
}

TEST(ExpensePaging, AnyRowInsideAPageSnapsToItsStart) {
  EXPECT_EQ(pageAt(14, 7, 8).first, 6);
  EXPECT_EQ(pageAt(14, 7, 11).first, 6);
  EXPECT_EQ(pageAt(14, 7, 13).first, 12);
}

TEST(ExpensePaging, EveryRowIsOnExactlyOnePage) {
  for (int fit = 2; fit <= 9; ++fit) {
    for (int count = 0; count <= 40; ++count) {
      int covered = 0;
      int first = 0;
      for (int guard = 0; guard < 50 && covered < count; ++guard) {
        const ExpensePage p = pageAt(count, fit, first);
        ASSERT_EQ(p.first, covered) << "fit " << fit << " count " << count;
        ASSERT_GT(p.shown, 0);
        ASSERT_LE(p.shown + (p.paged ? 1 : 0), fit);
        covered += p.shown;
        first = covered;
      }
      EXPECT_EQ(covered, count);
    }
  }
}

TEST(ExpensePaging, SwipesStopAtTheEnds) {
  EXPECT_EQ(stepPage(14, 7, 0, -1, false).first, 0);
  EXPECT_EQ(stepPage(14, 7, 0, 1, false).first, 6);
  EXPECT_EQ(stepPage(14, 7, 6, 1, false).first, 12);
  EXPECT_EQ(stepPage(14, 7, 12, 1, false).first, 12);
  EXPECT_EQ(stepPage(14, 7, 12, -1, false).first, 6);
}

TEST(ExpensePaging, TheTapWrapsFromTheLastPageToTheFirst) {
  const ExpensePage p = stepPage(14, 7, 12, 1, true);
  EXPECT_EQ(p.first, 0);
  EXPECT_EQ(p.shown, 6);
  EXPECT_EQ(stepPage(14, 7, 0, 1, true).first, 6);
}

TEST(ExpensePaging, NothingFitsOrNothingToShow) {
  EXPECT_EQ(pageAt(5, 0, 0).shown, 0);
  EXPECT_EQ(pageAt(0, 6, 0).shown, 0);
  EXPECT_EQ(stepPage(0, 6, 0, 1, true).shown, 0);
}

TEST(ExpensePaging, ASingleLineStillShowsOneRowPerPage) {
  EXPECT_EQ(rowsPerPage(3, 1), 1);
  EXPECT_EQ(pageAt(3, 1, 2).first, 2);
}
