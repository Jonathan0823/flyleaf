#include <gtest/gtest.h>

#include <set>
#include <string>

#include "HabitCalendarView.h"
#include "tasks/TaskRules.h"

using namespace habits;

namespace {
struct Ticks {
  std::set<int64_t> days;
  TickedFn fn() {
    return [this](int64_t d) { return days.count(d) > 0; };
  }
  void add(int y, int m, int d) { days.insert(tasks::dayOfCivil(y, m, d)); }
};
}  // namespace

TEST(MonthStats, CountsTicksAndDaysUpToTodayInTheCurrentMonth) {
  Ticks t;
  t.add(2026, 12, 1);
  t.add(2026, 12, 5);
  t.add(2026, 12, 11);
  t.add(2026, 11, 30);  // another month: not counted
  const MonthStats s = monthStats(2026, 12, tasks::dayOfCivil(2026, 12, 11), t.fn());
  EXPECT_EQ(s.ticked, 3u);
  EXPECT_EQ(s.daysSoFar, 11u);
}

TEST(MonthStats, APastMonthCountsAllItsDays) {
  Ticks t;
  t.add(2026, 2, 1);
  t.add(2026, 2, 28);
  const MonthStats s = monthStats(2026, 2, tasks::dayOfCivil(2026, 12, 11), t.fn());
  EXPECT_EQ(s.ticked, 2u);
  EXPECT_EQ(s.daysSoFar, 28u);
}

TEST(MonthStats, ALeapFebruaryHas29Days) {
  Ticks t;
  const MonthStats s = monthStats(2024, 2, tasks::dayOfCivil(2026, 12, 11), t.fn());
  EXPECT_EQ(s.daysSoFar, 29u);
}

TEST(MonthStats, AFutureMonthHasNoDaysSoFarAndNoTicks) {
  Ticks t;
  t.add(2027, 1, 3);  // a Tick can't exist in the future, but the strip must not count it
  const MonthStats s = monthStats(2027, 1, tasks::dayOfCivil(2026, 12, 11), t.fn());
  EXPECT_EQ(s.ticked, 0u);
  EXPECT_EQ(s.daysSoFar, 0u);
}

TEST(MonthStats, TicksAfterTodayInTheCurrentMonthAreIgnored) {
  Ticks t;
  t.add(2026, 12, 12);
  const MonthStats s = monthStats(2026, 12, tasks::dayOfCivil(2026, 12, 11), t.fn());
  EXPECT_EQ(s.ticked, 0u);
}

TEST(NeighbourMonth, PreviousMonthAcrossAYearBoundary) {
  const MonthArrow a = neighbourMonth(2027, 1, -1, 2027, 1);
  EXPECT_EQ(a.year, 2026);
  EXPECT_EQ(a.month, 12);
  EXPECT_FALSE(a.future);
}

TEST(NeighbourMonth, NextMonthAcrossAYearBoundaryIsFutureWhenItIsAfterToday) {
  const MonthArrow a = neighbourMonth(2026, 12, 1, 2026, 12);
  EXPECT_EQ(a.year, 2027);
  EXPECT_EQ(a.month, 1);
  EXPECT_TRUE(a.future);
}

TEST(NeighbourMonth, NextMonthOfAPastMonthIsNotFuture) {
  const MonthArrow a = neighbourMonth(2026, 10, 1, 2026, 12);
  EXPECT_EQ(a.year, 2026);
  EXPECT_EQ(a.month, 11);
  EXPECT_FALSE(a.future);
}

TEST(NeighbourMonth, NextMonthThatIsTheCurrentMonthIsNotFuture) {
  const MonthArrow a = neighbourMonth(2026, 11, 1, 2026, 12);
  EXPECT_EQ(a.month, 12);
  EXPECT_FALSE(a.future);
}

TEST(NeighbourMonth, PreviousFromJanuaryStaysInRange) {
  const MonthArrow a = neighbourMonth(2026, 1, -1, 2026, 12);
  EXPECT_EQ(a.year, 2025);
  EXPECT_EQ(a.month, 12);
}

TEST(ShortName, CutsToThreeLetters) {
  char out[16];
  shortMonthName("November", out, sizeof(out));
  EXPECT_STREQ(out, "Nov");
}

TEST(ShortName, KeepsAShortNameWhole) {
  char out[16];
  shortMonthName("May", out, sizeof(out));
  EXPECT_STREQ(out, "May");
}

TEST(ShortName, NeverSplitsAMultiByteLetter) {
  char out[16];
  shortMonthName("M\xC3\xA4rz", out, sizeof(out));  // "Marz" with an umlaut: 3 letters, 4 bytes
  EXPECT_EQ(std::string(out), "M\xC3\xA4r");
}

TEST(ShortName, FitsASmallBuffer) {
  char out[3];
  shortMonthName("December", out, sizeof(out));
  EXPECT_STREQ(out, "De");
}
