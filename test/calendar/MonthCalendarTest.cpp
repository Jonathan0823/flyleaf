#include <gtest/gtest.h>

#include <vector>

#include "calendar/MonthCalendar.h"

using calendar::MonthCalendar;

TEST(MonthCalendar, December2026StartsOnATuesdayAndNeedsFiveRows) {
  MonthCalendar c;
  c.setMonth(2026, 12);
  EXPECT_EQ(c.length(), 31);
  EXPECT_EQ(c.firstColumn(), 1);  // 1 December 2026 is a Tuesday, Monday = 0
  EXPECT_EQ(c.rows(), 5);
}

TEST(MonthCalendar, RowCountPerMonth) {
  MonthCalendar c;
  c.setMonth(2021, 2);  // 1 Feb 2021 was a Monday: 28 Days fit four weeks
  EXPECT_EQ(c.firstColumn(), 0);
  EXPECT_EQ(c.rows(), 4);
  c.setMonth(2016, 2);  // leap year, also a Monday
  EXPECT_EQ(c.length(), 29);
  EXPECT_EQ(c.rows(), 5);
  c.setMonth(2026, 8);  // 1 Aug 2026 is a Saturday: 31 Days spill into a sixth row
  EXPECT_EQ(c.firstColumn(), 5);
  EXPECT_EQ(c.rows(), 6);
}

TEST(MonthCalendar, ShiftMonthWrapsTheYear) {
  int y = 2026, m = 1;
  calendar::shiftMonth(y, m, -1);
  EXPECT_EQ(y, 2025);
  EXPECT_EQ(m, 12);
  calendar::shiftMonth(y, m, 2);
  EXPECT_EQ(y, 2026);
  EXPECT_EQ(m, 2);
}

TEST(MonthCalendar, FirstDayIsTheDayOfThe1st) {
  MonthCalendar a, b;
  a.setMonth(2026, 12);
  b.setMonth(2026, 11);
  EXPECT_EQ(a.firstDay() - b.firstDay(), 30);
  EXPECT_EQ(a.dayOf(1), a.firstDay());
  EXPECT_EQ(a.dayOf(31), a.firstDay() + 30);
}

TEST(MonthCalendar, LayoutSizesCellsForSixRowsAndCentresTheGrid) {
  MonthCalendar c;
  c.setMonth(2026, 12);
  c.layout(10, 70, 0, 600, 24);  // 70 wide: cells 10 wide
  EXPECT_EQ(c.cellW(), 10);
  EXPECT_EQ(c.cellH(), 24);         // 600 / 6 = 100, capped at the cell width, floored at 24
  c.layout(20, 470, 100, 400, 24);  // left, width, top, room below the top, smallest cell height
  EXPECT_EQ(c.cellW(), 67);
  EXPECT_EQ(c.cellH(), 66);  // 400 / 6
  EXPECT_EQ(c.gridX(), 20 + (470 - 67 * 7) / 2);
}

TEST(MonthCalendar, TapPositionMapsToItsDay) {
  MonthCalendar c;
  c.setMonth(2026, 12);           // the 1st is in column 1
  c.layout(0, 70, 100, 600, 10);  // cells 10 wide, 10 high
  ASSERT_EQ(c.cellW(), 10);
  ASSERT_EQ(c.cellH(), 10);
  EXPECT_EQ(c.dayAt(15, 105), 1);   // row 0, column 1
  EXPECT_EQ(c.dayAt(65, 105), 6);   // row 0, column 6
  EXPECT_EQ(c.dayAt(5, 115), 7);    // row 1, column 0
  EXPECT_EQ(c.dayAt(35, 145), 31);  // row 4, column 3: 4*7+3-1+1 = 31
}

TEST(MonthCalendar, TapsOutsideTheMonthAreIgnored) {
  MonthCalendar c;
  c.setMonth(2026, 12);
  c.layout(0, 70, 100, 600, 10);
  EXPECT_EQ(c.dayAt(5, 105), 0);   // before the 1st
  EXPECT_EQ(c.dayAt(45, 145), 0);  // after the 31st
  EXPECT_EQ(c.dayAt(15, 155), 0);  // below the last row
  EXPECT_EQ(c.dayAt(15, 95), 0);   // above the grid
  EXPECT_EQ(c.dayAt(-1, 105), 0);  // left of the grid
  EXPECT_EQ(c.dayAt(70, 105), 0);  // right of the grid
}

TEST(MonthCalendar, TapSelectsTheDayAndReportsIt) {
  MonthCalendar c;
  c.setMonth(2026, 12);
  c.layout(0, 70, 100, 600, 10);
  EXPECT_EQ(c.selected(), 0);
  int64_t day = 0;
  EXPECT_TRUE(c.tap(15, 105, day));
  EXPECT_EQ(day, c.dayOf(1));
  EXPECT_EQ(c.selected(), 1);
  EXPECT_FALSE(c.tap(5, 105, day));  // a miss leaves the selection alone
  EXPECT_EQ(c.selected(), 1);
  c.setMonth(2027, 1);  // a new month clears the selection
  EXPECT_EQ(c.selected(), 0);
}

TEST(MonthCalendar, SelectIgnoresDaysOutsideTheMonth) {
  MonthCalendar c;
  c.setMonth(2026, 12);
  c.select(31);
  EXPECT_EQ(c.selected(), 31);
  c.select(32);
  EXPECT_EQ(c.selected(), 31);
  c.select(0);
  EXPECT_EQ(c.selected(), 31);
}

TEST(MonthCalendar, EveryDayIsVisitedOnceInItsCell) {
  MonthCalendar c;
  c.setMonth(2026, 12);
  c.layout(0, 70, 100, 600, 10);
  std::vector<int> seen;
  c.forEachCell([&](int dom, int64_t day, const calendar::CellRect& r) {
    seen.push_back(dom);
    EXPECT_EQ(day, c.dayOf(dom));
    EXPECT_EQ(c.dayAt(r.x + 1, r.y + 1), dom);
  });
  ASSERT_EQ(seen.size(), 31u);
  EXPECT_EQ(seen.front(), 1);
  EXPECT_EQ(seen.back(), 31);
}
