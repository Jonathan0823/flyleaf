#include <gtest/gtest.h>

#include <vector>

#include "calendar/MonthCalendar.h"
#include "calendar/WeekStart.h"
#include "tasks/TaskRules.h"

using calendar::MonthCalendar;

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

// Week mode (#188): the grid shows only the week of the selected Day, in the same cells as the full month.
TEST(MonthCalendarWeek, ShowsOnlyTheSelectedDaysWeekInRowZero) {
  MonthCalendar c;
  c.setMonth(2026, 12);  // the 1st is a Tuesday (column 1)
  c.layout(0, 70, 100, 600, 10);
  c.select(12);  // Saturday: the week of Mon 7 to Sun 13
  c.setWeekOnly(true);
  EXPECT_EQ(c.shownRows(), 1);
  std::vector<int> seen;
  c.forEachCell([&](int dom, int64_t, const calendar::CellRect& r) {
    seen.push_back(dom);
    EXPECT_EQ(r.y, 100);
    EXPECT_EQ(r.h, c.cellH());
  });
  EXPECT_EQ(seen, (std::vector<int>{7, 8, 9, 10, 11, 12, 13}));
  EXPECT_EQ(c.cellRect(7).x, 0);
  EXPECT_EQ(c.cellRect(13).x, 60);
}

TEST(MonthCalendarWeek, CellHeightMatchesTheFullMonth) {
  MonthCalendar full, week;
  full.setMonth(2026, 12);
  week.setMonth(2026, 12);
  week.select(12);
  week.setWeekOnly(true);
  full.layout(0, 70, 100, 600, 10);
  week.layout(0, 70, 100, 600, 10);
  EXPECT_EQ(week.cellH(), full.cellH());
  EXPECT_EQ(week.cellW(), full.cellW());
}

TEST(MonthCalendarWeek, FirstWeekHasOnlyTheDaysOfTheMonth) {
  MonthCalendar c;
  c.setMonth(2026, 12);
  c.layout(0, 70, 100, 600, 10);
  c.select(1);
  c.setWeekOnly(true);
  std::vector<int> seen;
  c.forEachCell([&](int dom, int64_t, const calendar::CellRect&) { seen.push_back(dom); });
  EXPECT_EQ(seen, (std::vector<int>{1, 2, 3, 4, 5, 6}));
  EXPECT_EQ(c.dayAt(5, 105), 0);  // Monday before the 1st: blank
  EXPECT_EQ(c.dayAt(15, 105), 1);
}

TEST(MonthCalendarWeek, LastWeekHasOnlyTheDaysOfTheMonth) {
  MonthCalendar c;
  c.setMonth(2026, 12);
  c.layout(0, 70, 100, 600, 10);
  c.select(31);
  c.setWeekOnly(true);
  std::vector<int> seen;
  c.forEachCell([&](int dom, int64_t, const calendar::CellRect&) { seen.push_back(dom); });
  EXPECT_EQ(seen, (std::vector<int>{28, 29, 30, 31}));
  EXPECT_EQ(c.dayAt(35, 105), 31);
  EXPECT_EQ(c.dayAt(45, 105), 0);  // Friday after the 31st: blank
}

TEST(MonthCalendarWeek, SixthRowMonthEndsInAOneDayWeek) {
  MonthCalendar c;
  c.setMonth(2026, 8);  // 1 Aug is a Saturday; the 31st is alone in a sixth row
  c.layout(0, 70, 100, 600, 10);
  c.select(31);
  c.setWeekOnly(true);
  EXPECT_EQ(c.dayAt(5, 105), 31);
  EXPECT_EQ(c.dayAt(15, 105), 0);
  c.select(1);
  EXPECT_EQ(c.dayAt(55, 105), 1);
  EXPECT_EQ(c.dayAt(65, 105), 2);
}

TEST(MonthCalendarWeek, TapsOutsideTheStripAreIgnoredAndTapSelects) {
  MonthCalendar c;
  c.setMonth(2026, 12);
  c.layout(0, 70, 100, 600, 10);
  c.select(12);
  c.setWeekOnly(true);
  int64_t day = 0;
  EXPECT_FALSE(c.tap(15, 115, day));  // where the second row of the month was
  EXPECT_FALSE(c.tap(15, 95, day));
  EXPECT_EQ(c.selected(), 12);
  EXPECT_TRUE(c.tap(15, 105, day));  // Tuesday 8
  EXPECT_EQ(day, c.dayOf(8));
  EXPECT_EQ(c.selected(), 8);
}

TEST(MonthCalendarWeek, StripFollowsTheSelectedDay) {
  MonthCalendar c;
  c.setMonth(2026, 12);
  c.layout(0, 70, 100, 600, 10);
  c.select(12);
  c.setWeekOnly(true);
  c.select(14);  // next Monday
  EXPECT_EQ(c.dayAt(5, 105), 14);
  EXPECT_EQ(c.dayAt(5, 95), 0);
}

TEST(MonthCalendarWeek, OffByDefaultAndHabitBehaviourIsUnchanged) {
  MonthCalendar c;
  c.setMonth(2026, 12);
  c.select(12);
  EXPECT_EQ(c.shownRows(), c.rows());
  c.setWeekOnly(true);
  c.setWeekOnly(false);
  c.layout(0, 70, 100, 600, 10);
  EXPECT_EQ(c.dayAt(15, 105), 1);
  EXPECT_EQ(c.dayAt(5, 115), 7);
}

TEST(WeekStart, SettingValuesMapToTheWeekdayThatOpensTheWeek) {
  EXPECT_EQ(calendar::firstWeekday(calendar::kWeekStartMonday), 0);
  EXPECT_EQ(calendar::firstWeekday(calendar::kWeekStartSunday), 6);
  EXPECT_EQ(calendar::firstWeekday(calendar::kWeekStartSaturday), 5);
  EXPECT_EQ(calendar::firstWeekday(200), 0);  // an unknown value falls back to Monday
}

TEST(WeekStart, ColumnsAndWeekdaysAreInverse) {
  for (int first : {0, 5, 6}) {
    for (int weekday = 0; weekday < 7; ++weekday) {
      const int column = calendar::columnOf(weekday, first);
      EXPECT_GE(column, 0);
      EXPECT_LT(column, 7);
      EXPECT_EQ(calendar::weekdayAt(column, first), weekday);
    }
    EXPECT_EQ(calendar::columnOf(first, first), 0);
  }
}

TEST(WeekStart, TheWeekStartOfADayForEachStartDay) {
  // 2026-12-17 is a Thursday.
  const int64_t thursday = tasks::dayOfCivil(2026, 12, 17);
  EXPECT_EQ(calendar::weekStartOf(thursday, 0), tasks::dayOfCivil(2026, 12, 14));  // Monday
  EXPECT_EQ(calendar::weekStartOf(thursday, 6), tasks::dayOfCivil(2026, 12, 13));  // Sunday
  EXPECT_EQ(calendar::weekStartOf(thursday, 5), tasks::dayOfCivil(2026, 12, 12));  // Saturday
  // A day that opens the week is its own start.
  const int64_t sunday = tasks::dayOfCivil(2026, 12, 13);
  EXPECT_EQ(calendar::weekStartOf(sunday, 6), sunday);
  EXPECT_EQ(calendar::weekStartOf(sunday, 0), tasks::dayOfCivil(2026, 12, 7));
}

TEST(MonthCalendar, FirstColumnFollowsTheWeekStartForMonthsStartingOnEachWeekday) {
  // 1 Mar 2021 was a Monday; the 1st of the next six months fall on Mon+... each weekday in turn.
  struct Case {
    int year, month, weekday;  // weekday of the 1st, Monday = 0
  };
  const Case cases[] = {{2021, 3, 0}, {2021, 6, 1},  {2021, 9, 2}, {2021, 12, 2},
                        {2021, 4, 3}, {2021, 10, 4}, {2021, 5, 5}, {2021, 8, 6}};
  for (const Case& c : cases) {
    for (int first : {0, 6, 5}) {
      MonthCalendar cal;
      cal.setWeekStart(first);
      cal.setMonth(c.year, c.month);
      ASSERT_EQ(tasks::weekdayOfDay(cal.firstDay()), c.weekday);
      EXPECT_EQ(cal.firstColumn(), calendar::columnOf(c.weekday, first));
      EXPECT_EQ(cal.rows(), (cal.firstColumn() + cal.length() + 6) / 7);
    }
  }
}

TEST(MonthCalendar, SundayFirstPutsTheMonthInTheRightCells) {
  MonthCalendar c;
  c.setWeekStart(6);
  c.setMonth(2026, 8);  // 1 Aug 2026 is a Saturday: the last column when Sunday opens the week
  EXPECT_EQ(c.firstColumn(), 6);
  EXPECT_EQ(c.rows(), 6);
  c.layout(0, 70, 0, 600, 24);
  const calendar::CellRect first = c.cellRect(1);
  EXPECT_EQ(first.x, 60);
  EXPECT_EQ(first.y, 0);
  EXPECT_EQ(c.cellRect(2).x, 0);  // Sunday 2 Aug starts the next row
  EXPECT_EQ(c.cellRect(2).y, c.cellH());
  EXPECT_EQ(c.dayAt(65, 5), 1);
  EXPECT_EQ(c.dayAt(5, 5), 0);  // before the 1st
  EXPECT_EQ(c.dayAt(5, c.cellH() + 1), 2);
}

TEST(MonthCalendar, ChangingTheWeekStartKeepsTheMonthAndSelection) {
  MonthCalendar c;
  c.setMonth(2026, 8);
  c.select(10);
  EXPECT_EQ(c.firstColumn(), 5);
  c.setWeekStart(5);  // Saturday first: the 1st (a Saturday) opens the grid
  EXPECT_EQ(c.firstColumn(), 0);
  EXPECT_EQ(c.selected(), 10);
  EXPECT_EQ(c.month(), 8);
}

TEST(MonthCalendar, WeekOnlyShowsTheWeekFromTheWeekStart) {
  MonthCalendar c;
  c.setWeekStart(6);
  c.setMonth(2026, 12);  // 1 Dec 2026 is a Tuesday: column 2 when Sunday opens the week
  c.select(13);          // a Sunday
  c.setWeekOnly(true);
  int first = 0, last = 0;
  c.forEachCell([&](int dom, int64_t, const calendar::CellRect&) {
    if (first == 0) first = dom;
    last = dom;
  });
  EXPECT_EQ(first, 13);
  EXPECT_EQ(last, 19);
}
