#include <gtest/gtest.h>

#include "ExpensePaging.h"

using namespace expenses;

// Rows are 40 px high and the paging line 24 px, so a room of 300 px holds 7 rows or 6 rows plus the line.
constexpr int kRowH = 40;
constexpr int kLineH = 24;
constexpr int kRoom = 300;

TEST(ExpensePaging, AllRowsWhenTheyFit) {
  EXPECT_EQ(rowsPerPage(7, kRoom, kRowH, kLineH), 7);
  EXPECT_EQ(rowsPerPage(1, kRowH, kRowH, kLineH), 1);
  const ExpensePage p = pageAt(5, rowsPerPage(5, kRoom, kRowH, kLineH), 0);
  EXPECT_EQ(p.shown, 5);
  EXPECT_FALSE(p.paged);
  EXPECT_EQ(pagingLine(p, true), PagingLine::None);
  EXPECT_EQ(pagingLine(p, false), PagingLine::None);
}

TEST(ExpensePaging, ALongListGivesTheLineItsOwnHeight) {
  EXPECT_EQ(rowsPerPage(14, kRoom, kRowH, kLineH), 6);  // (300 - 24) / 40
  EXPECT_EQ(rowsPerPage(8, kRoom, kRowH, kLineH), 6);
  EXPECT_EQ(rowsPerPage(8, 264, kRowH, kLineH), 6);
  EXPECT_EQ(rowsPerPage(8, 263, kRowH, kLineH), 5);
}

TEST(ExpensePaging, AtLeastOneRowWhileARowFits) {
  EXPECT_EQ(rowsPerPage(3, 50, kRowH, kLineH), 1);
  EXPECT_EQ(rowsPerPage(3, kRowH, kRowH, kLineH), 1);
  EXPECT_EQ(rowsPerPage(3, kRowH - 1, kRowH, kLineH), 0);
  EXPECT_EQ(rowsPerPage(0, kRoom, kRowH, kLineH), 0);
}

TEST(ExpensePaging, TheLastPageIsShortAndDoesNotOverlap) {
  const ExpensePage last = pageAt(14, 6, 12);
  EXPECT_EQ(last.first, 12);
  EXPECT_EQ(last.shown, 2);  // "13-14 of 14"
  EXPECT_TRUE(last.paged);
}

TEST(ExpensePaging, AnyRowInsideAPageSnapsToItsStart) {
  EXPECT_EQ(pageAt(14, 6, 8).first, 6);
  EXPECT_EQ(pageAt(14, 6, 11).first, 6);
  EXPECT_EQ(pageAt(14, 6, 13).first, 12);
}

TEST(ExpensePaging, EveryRowIsOnExactlyOnePage) {
  for (int perPage = 1; perPage <= 9; ++perPage) {
    for (int count = 0; count <= 40; ++count) {
      int covered = 0;
      for (int guard = 0; guard < 50 && covered < count; ++guard) {
        const ExpensePage p = pageAt(count, perPage, covered);
        ASSERT_EQ(p.first, covered) << "perPage " << perPage << " count " << count;
        ASSERT_GT(p.shown, 0);
        ASSERT_LE(p.shown, perPage);
        covered += p.shown;
      }
      EXPECT_EQ(covered, count);
    }
  }
}

TEST(ExpensePaging, SwipesStopAtTheEnds) {
  EXPECT_EQ(stepPage(14, 6, 0, -1, false).first, 0);
  EXPECT_EQ(stepPage(14, 6, 0, 1, false).first, 6);
  EXPECT_EQ(stepPage(14, 6, 6, 1, false).first, 12);
  EXPECT_EQ(stepPage(14, 6, 12, 1, false).first, 12);
  EXPECT_EQ(stepPage(14, 6, 12, -1, false).first, 6);
}

TEST(ExpensePaging, TheTapWrapsFromTheLastPageToTheFirst) {
  const ExpensePage p = stepPage(14, 6, 12, 1, true);
  EXPECT_EQ(p.first, 0);
  EXPECT_EQ(p.shown, 6);
  EXPECT_EQ(stepPage(14, 6, 0, 1, true).first, 6);
}

TEST(ExpensePaging, NothingFitsOrNothingToShow) {
  EXPECT_EQ(pageAt(5, 0, 0).shown, 0);
  EXPECT_EQ(pageAt(0, 6, 0).shown, 0);
  EXPECT_EQ(stepPage(0, 6, 0, 1, true).shown, 0);
}

TEST(ExpensePaging, MoreOnlyOnTheFirstPageWhenItFoldsTheCalendar) {
  EXPECT_EQ(pagingLine(pageAt(14, 6, 0), true), PagingLine::More);
  EXPECT_EQ(pagingLine(pageAt(14, 6, 6), true), PagingLine::Position);
  EXPECT_EQ(pagingLine(pageAt(14, 6, 12), true), PagingLine::Position);
}

TEST(ExpensePaging, PositionOnEveryPageWhenMoreCannotFoldAnything) {
  EXPECT_EQ(pagingLine(pageAt(14, 6, 0), false), PagingLine::Position);
  EXPECT_EQ(pagingLine(pageAt(14, 6, 6), false), PagingLine::Position);
}
