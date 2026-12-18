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

// The Category step: 12 tiles a page.
TEST(ExpensePaging, CategoryPageCountForZero12_13And24Categories) {
  EXPECT_EQ(pageCount(0, 12), 0);
  EXPECT_EQ(pageCount(12, 12), 1);
  EXPECT_EQ(pageCount(13, 12), 2);
  EXPECT_EQ(pageCount(24, 12), 2);
  EXPECT_EQ(pageCount(5, 0), 0);
}

TEST(ExpensePaging, CategoryPagesHoldTheirTiles) {
  EXPECT_EQ(pageAt(0, 12, 0).shown, 0);
  EXPECT_FALSE(pageAt(12, 12, 0).paged);
  EXPECT_EQ(pageAt(12, 12, 0).shown, 12);
  const ExpensePage first = pageAt(13, 12, 0);
  EXPECT_TRUE(first.paged);
  EXPECT_EQ(first.shown, 12);
  const ExpensePage second = pageAt(13, 12, 12);
  EXPECT_EQ(second.first, 12);
  EXPECT_EQ(second.shown, 1);
  const ExpensePage full = pageAt(24, 12, 23);
  EXPECT_EQ(full.first, 12);
  EXPECT_EQ(full.shown, 12);
}

TEST(ExpensePaging, PageOfAnIndex) {
  EXPECT_EQ(pageOf(0, 12, 0), 0);
  EXPECT_EQ(pageOf(12, 12, 11), 0);
  EXPECT_EQ(pageOf(13, 12, 11), 0);
  EXPECT_EQ(pageOf(13, 12, 12), 1);
  EXPECT_EQ(pageOf(24, 12, 23), 1);
  EXPECT_EQ(pageOf(24, 12, 99), 1);  // clamped into the list
  EXPECT_EQ(pageOf(24, 12, -3), 0);
}

TEST(ExpensePaging, OnePageFocusClampsAsBefore) {
  // 8 tiles + More + Add = 10 stops.
  EXPECT_EQ(stepCategoryFocus(8, 12, 2, 0, -1, 3, 0), 0);
  EXPECT_EQ(stepCategoryFocus(8, 12, 2, 9, 1, 3, 0), 9);
  EXPECT_EQ(stepCategoryFocus(8, 12, 2, 7, 1, 3, 0), 8);
  EXPECT_EQ(stepCategoryFocus(8, 12, 2, 6, 3, 3, 0), 9);
  EXPECT_EQ(stepCategoryFocus(8, 12, 2, 1, -3, 3, 0), 0);
  EXPECT_EQ(stepCategoryFocus(12, 12, 1, 11, 1, 3, 0), 12);
}

TEST(ExpensePaging, RightPastTheLastTileOfAPageGoesToTheNextPage) {
  EXPECT_EQ(stepCategoryFocus(24, 12, 2, 11, 1, 3, 0), 12);
  EXPECT_EQ(stepCategoryFocus(24, 12, 2, 12, -1, 3, 12), 11);
  EXPECT_EQ(stepCategoryFocus(24, 12, 2, 5, 1, 3, 0), 6);
}

TEST(ExpensePaging, FocusWrapsRoundAcrossPagesAndFooter) {
  EXPECT_EQ(stepCategoryFocus(24, 12, 2, 23, 1, 3, 12), 24);  // More
  EXPECT_EQ(stepCategoryFocus(24, 12, 2, 25, 1, 3, 12), 0);   // past + Add: the first tile
  EXPECT_EQ(stepCategoryFocus(24, 12, 2, 0, -1, 3, 0), 25);   // before the first tile: + Add
  EXPECT_EQ(stepCategoryFocus(13, 12, 2, 12, 1, 3, 12), 13);
}

TEST(ExpensePaging, UpAndDownStayOnThePage) {
  EXPECT_EQ(stepCategoryFocus(24, 12, 2, 4, 3, 3, 0), 7);
  EXPECT_EQ(stepCategoryFocus(24, 12, 2, 10, 3, 3, 0), 24);  // below the page: More
  EXPECT_EQ(stepCategoryFocus(24, 12, 2, 2, -3, 3, 0), 0);   // top row stays
  EXPECT_EQ(stepCategoryFocus(24, 12, 2, 12, -3, 3, 12), 12);
  EXPECT_EQ(stepCategoryFocus(24, 12, 2, 20, 3, 3, 12), 23);   // within the page, still a tile
  EXPECT_EQ(stepCategoryFocus(24, 12, 2, 25, -3, 3, 12), 23);  // from the footer, back to the page's last tile
  EXPECT_EQ(stepCategoryFocus(24, 12, 2, 24, 3, 3, 12), 25);
}

TEST(ExpensePaging, UpFromTheFooterKeepsThePageShown) {
  // Page 1 of 24 shown, Down to More, then Up: back to page 1's last tile, not page 2's.
  EXPECT_EQ(stepCategoryFocus(24, 12, 2, 10, 3, 3, 0), 24);
  EXPECT_EQ(stepCategoryFocus(24, 12, 2, 24, -3, 3, 0), 11);
  EXPECT_EQ(stepCategoryFocus(24, 12, 2, 25, -3, 3, 0), 11);
}
