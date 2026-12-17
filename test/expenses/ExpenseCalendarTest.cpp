#include <gtest/gtest.h>

#include <cstring>
#include <vector>

#include "ExpenseCalendar.h"
#include "tasks/TaskRules.h"

using namespace expenses;

namespace {
Expense on(int year, int month, int dom, int64_t amount, const char* cur = "IDR") {
  Expense e;
  std::strcpy(e.cur, cur);
  e.day = tasks::dayOfCivil(year, month, dom);
  e.amount = amount;
  return e;
}
}  // namespace

TEST(MonthSpend, TotalsEachDayOfTheMonth) {
  const std::vector<Expense> items = {on(2026, 12, 9, 25000), on(2026, 12, 9, 15000), on(2026, 12, 1, 7000),
                                      on(2026, 12, 31, 3000)};
  MonthSpend spend;
  spend.build(items, tasks::dayOfCivil(2026, 12, 1), 31);
  EXPECT_EQ(spend.on(9), 40000);
  EXPECT_EQ(spend.on(1), 7000);
  EXPECT_EQ(spend.on(31), 3000);
  EXPECT_EQ(spend.on(2), 0);
  EXPECT_EQ(spend.biggest(), 40000);
  EXPECT_EQ(spend.total(), 50000);
}

TEST(MonthSpend, IgnoresExpensesOutsideTheMonthAndOutOfRangeDays) {
  const std::vector<Expense> items = {on(2026, 11, 30, 999), on(2027, 1, 1, 999), on(2026, 12, 5, 100)};
  MonthSpend spend;
  spend.build(items, tasks::dayOfCivil(2026, 12, 1), 31);
  EXPECT_EQ(spend.total(), 100);
  EXPECT_EQ(spend.on(0), 0);
  EXPECT_EQ(spend.on(32), 0);
  EXPECT_EQ(spend.on(-1), 0);
}

TEST(MonthSpend, ShortMonthsAndAnEmptyMonth) {
  MonthSpend spend;
  spend.build({}, tasks::dayOfCivil(2026, 2, 1), 28);
  EXPECT_EQ(spend.biggest(), 0);
  EXPECT_EQ(spend.total(), 0);
  const std::vector<Expense> items = {on(2026, 2, 28, 10), on(2026, 3, 1, 10)};
  spend.build(items, tasks::dayOfCivil(2026, 2, 1), 28);
  EXPECT_EQ(spend.on(28), 10);
  EXPECT_EQ(spend.total(), 10);
}

TEST(MonthSpend, BuildingAgainReplacesTheOldTotals) {
  MonthSpend spend;
  const std::vector<Expense> first = {on(2026, 12, 9, 500)};
  spend.build(first, tasks::dayOfCivil(2026, 12, 1), 31);
  spend.build({}, tasks::dayOfCivil(2026, 11, 1), 30);
  EXPECT_EQ(spend.on(9), 0);
  EXPECT_EQ(spend.total(), 0);
}

TEST(ShadeLevel, NoSpendIsWhiteWhateverTheBiggestDay) {
  EXPECT_EQ(shadeLevel(0, 0), 0);
  EXPECT_EQ(shadeLevel(0, 100000), 0);
}

TEST(ShadeLevel, ThirdsOfTheBiggestDay) {
  EXPECT_EQ(shadeLevel(1, 1000), 1);
  EXPECT_EQ(shadeLevel(339, 1000), 1);
  EXPECT_EQ(shadeLevel(340, 1000), 2);
  EXPECT_EQ(shadeLevel(669, 1000), 2);
  EXPECT_EQ(shadeLevel(670, 1000), 3);
  EXPECT_EQ(shadeLevel(1000, 1000), 3);
  EXPECT_EQ(shadeLevel(kMaxAmount * 31, kMaxAmount * 31), 3);  // largest amounts do not overflow
  EXPECT_EQ(shadeLevel(kMaxAmount, kMaxAmount * 31), 1);
}

TEST(ShortAmount, ThousandsAreKAndMillionsAreM) {
  EXPECT_EQ(shortAmount(0), "");
  EXPECT_EQ(shortAmount(999), "999");
  EXPECT_EQ(shortAmount(1000), "1k");
  EXPECT_EQ(shortAmount(49000), "49k");
  EXPECT_EQ(shortAmount(49999), "49k");
  EXPECT_EQ(shortAmount(999999), "999k");
  EXPECT_EQ(shortAmount(1000000), "1.0M");
  EXPECT_EQ(shortAmount(1200000), "1.2M");
  EXPECT_EQ(shortAmount(1249999), "1.2M");
  EXPECT_EQ(shortAmount(1250000), "1.3M");
  EXPECT_EQ(shortAmount(kMaxAmount), "1000.0M");
  // Whole millions for the narrowest calendar cells; below a million the same as shortAmount.
  const auto compact = [](int64_t amount) {
    char out[12];
    compactAmount(amount, out);
    return std::string(out);
  };
  for (const int64_t amount : {int64_t{0}, int64_t{999}, int64_t{1000}, int64_t{999999}}) {
    EXPECT_EQ(compact(amount), shortAmount(amount)) << amount;
  }
  EXPECT_EQ(compact(1200000), "1M");
  EXPECT_EQ(compact(1499999), "1M");
  EXPECT_EQ(compact(1500000), "2M");
}

TEST(StepDay, MovesOneDayAndCrossesIntoOtherMonths) {
  const int64_t today = tasks::dayOfCivil(2026, 12, 9);
  EXPECT_EQ(stepDay(tasks::dayOfCivil(2026, 12, 9), -1, today), tasks::dayOfCivil(2026, 12, 8));
  EXPECT_EQ(stepDay(tasks::dayOfCivil(2026, 12, 1), -1, today), tasks::dayOfCivil(2026, 11, 30));
  EXPECT_EQ(stepDay(tasks::dayOfCivil(2026, 11, 30), 1, today), tasks::dayOfCivil(2026, 12, 1));
}

TEST(StepDay, StopsAtTodayGoingForward) {
  const int64_t today = tasks::dayOfCivil(2026, 12, 9);
  EXPECT_EQ(stepDay(tasks::dayOfCivil(2026, 12, 8), 1, today), today);
  EXPECT_EQ(stepDay(today, 1, today), today);
  EXPECT_EQ(stepDay(tasks::dayOfCivil(2026, 12, 20), 1, today), tasks::dayOfCivil(2026, 12, 20));  // already past it
}

TEST(StepDay, StillStepsBackFromTodayAndAcrossMonths) {
  const int64_t today = tasks::dayOfCivil(2026, 12, 1);
  EXPECT_EQ(stepDay(today, -1, today), tasks::dayOfCivil(2026, 11, 30));
  EXPECT_EQ(stepDay(tasks::dayOfCivil(2026, 11, 30), 1, today), today);
}

TEST(StepDay, StopsBeforeTheEpochYear) {
  const int64_t today = tasks::dayOfCivil(2026, 12, 9);
  const int64_t first = tasks::dayOfCivil(1970, 1, 1);
  EXPECT_EQ(stepDay(first, -1, today), first);
}

TEST(DayForMonth, TodayInTheCurrentMonthElseTheFirst) {
  const int64_t today = tasks::dayOfCivil(2026, 12, 9);
  EXPECT_EQ(dayForMonth(2026, 12, today), today);
  EXPECT_EQ(dayForMonth(2026, 11, today), tasks::dayOfCivil(2026, 11, 1));
  EXPECT_EQ(dayForMonth(2025, 12, today), tasks::dayOfCivil(2025, 12, 1));
}

TEST(MonthShift, NoMonthAfterTheCurrentOne) {
  const int64_t today = tasks::dayOfCivil(2026, 12, 9);
  int year = 2026, month = 11;
  EXPECT_TRUE(shiftViewedMonth(year, month, 1, today));
  EXPECT_EQ(year, 2026);
  EXPECT_EQ(month, 12);
  EXPECT_FALSE(shiftViewedMonth(year, month, 1, today));
  EXPECT_EQ(month, 12);
}

TEST(MonthShift, WrapsTheYearBackwardAndStopsAtTheEpoch) {
  const int64_t today = tasks::dayOfCivil(2026, 12, 9);
  int year = 2026, month = 1;
  EXPECT_TRUE(shiftViewedMonth(year, month, -1, today));
  EXPECT_EQ(year, 2025);
  EXPECT_EQ(month, 12);
  year = 1970;
  month = 1;
  EXPECT_FALSE(shiftViewedMonth(year, month, -1, today));
  EXPECT_EQ(year, 1970);
  EXPECT_EQ(month, 1);
}

TEST(MonthSpend, CountsOnlyTheSelectedCurrencyAndReportsTheOthers) {
  const std::vector<Expense> items = {on(2026, 12, 9, 450, "USD"), on(2026, 12, 9, 25000), on(2026, 12, 3, 1000, "USD"),
                                      on(2026, 12, 3, 50, "EUR"), on(2027, 1, 3, 1, "EUR")};
  MonthSpend spend;
  spend.build(items, tasks::dayOfCivil(2026, 12, 1), 31, "USD");
  EXPECT_EQ(spend.total(), 1450);
  EXPECT_EQ(spend.on(9), 450);
  EXPECT_EQ(spend.on(3), 1000);
  EXPECT_EQ(spend.biggest(), 1000);
  EXPECT_EQ(spend.biggestDay(), 3);
  EXPECT_EQ(spend.others(), 2);  // IDR and EUR; January is outside the month
  spend.build(items, tasks::dayOfCivil(2026, 12, 1), 31);
  EXPECT_EQ(spend.total(), 25000);
  EXPECT_EQ(spend.others(), 3);
  spend.build({}, tasks::dayOfCivil(2026, 12, 1), 31, "USD");
  EXPECT_EQ(spend.others(), 0);
}

TEST(ShortAmount, UsesWholeMajorUnitsForTwoDecimalCurrencies) {
  EXPECT_EQ(shortAmount(0, 2), "");
  EXPECT_EQ(shortAmount(1, 2), "<1");
  EXPECT_EQ(shortAmount(99, 2), "<1");
  EXPECT_EQ(shortAmount(100, 2), "1");
  EXPECT_EQ(shortAmount(450, 2), "4");
  EXPECT_EQ(shortAmount(99'999, 2), "999");
  EXPECT_EQ(shortAmount(100'000, 2), "1k");
  EXPECT_EQ(shortAmount(123'456'789, 2), "1.2M");
  EXPECT_EQ(shortAmount(kMaxAmount, 2), "10.0M");
  EXPECT_EQ(shortAmount(49'000, 0), "49k");  // 0 decimals is the IDR / JPY behaviour
}

TEST(CompactAmount, UsesWholeMajorUnitsForTwoDecimalCurrencies) {
  char out[16];
  auto compact = [&](int64_t amount, int decimals) {
    compactAmount(amount, out, decimals);
    return std::string(out);
  };
  EXPECT_EQ(compact(0, 2), "");
  EXPECT_EQ(compact(5, 2), "<1");
  EXPECT_EQ(compact(450, 2), "4");
  EXPECT_EQ(compact(250'000, 2), "2k");
  EXPECT_EQ(compact(150'000'000, 2), "2M");
  EXPECT_EQ(compact(1'200'000, 0), "1M");
}
