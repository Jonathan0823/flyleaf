#include <gtest/gtest.h>

#include <cstdio>
#include <cstring>
#include <string>
#include <type_traits>
#include <vector>

#include "ExpenseCalendar.h"
#include "ExpenseSummary.h"
#include "tasks/TaskRules.h"

using namespace expenses;

namespace {
Expense spent(int year, int month, int dom, int64_t amount, const char* category = "Food") {
  Expense e;
  e.day = tasks::dayOfCivil(year, month, dom);
  e.amount = amount;
  e.category = category;
  return e;
}

Expense spentIn(const char* cur, int dom, int64_t amount, const char* category = "Food") {
  Expense e = spent(2026, 12, dom, amount, category);
  std::strcpy(e.cur, cur);
  return e;
}

// Lets a test run with no PSRAM left; restored on exit.
struct NoPsram {
  NoPsram() { records::psram::hostAllocBudget() = 0; }
  ~NoPsram() { records::psram::hostAllocBudget() = -1; }
};
}  // namespace

TEST(CategoryTotals, SumsEachCategoryAndSortsByAmount) {
  const std::vector<Expense> items = {spent(2026, 12, 1, 10000, "Coffee"), spent(2026, 12, 2, 50000, "Food"),
                                      spent(2026, 12, 3, 25000, "Coffee"), spent(2026, 12, 4, 60000, "Groceries")};
  CategoryTotals totals;
  ASSERT_TRUE(categoryTotals(items, tasks::dayOfCivil(2026, 12, 1), 31, totals));
  ASSERT_EQ(totals.size(), 3u);
  EXPECT_STREQ(totals[0].name, "Groceries");
  EXPECT_EQ(totals[0].amount, 60000);
  EXPECT_STREQ(totals[1].name, "Food");
  EXPECT_EQ(totals[1].amount, 50000);
  EXPECT_STREQ(totals[2].name, "Coffee");
  EXPECT_EQ(totals[2].amount, 35000);
}

TEST(CategoryTotals, EqualAmountsAreOrderedByName) {
  const std::vector<Expense> items = {spent(2026, 12, 1, 100, "Fun"), spent(2026, 12, 1, 100, "Coffee")};
  CategoryTotals totals;
  ASSERT_TRUE(categoryTotals(items, tasks::dayOfCivil(2026, 12, 1), 31, totals));
  ASSERT_EQ(totals.size(), 2u);
  EXPECT_STREQ(totals[0].name, "Coffee");
  EXPECT_STREQ(totals[1].name, "Fun");
}

TEST(CategoryTotals, IgnoresExpensesOutsideTheMonth) {
  const std::vector<Expense> items = {spent(2026, 11, 30, 999, "Food"), spent(2027, 1, 1, 999, "Food"),
                                      spent(2026, 12, 5, 100, "Fun")};
  CategoryTotals totals;
  ASSERT_TRUE(categoryTotals(items, tasks::dayOfCivil(2026, 12, 1), 31, totals));
  ASSERT_EQ(totals.size(), 1u);
  EXPECT_STREQ(totals[0].name, "Fun");
}

TEST(CategoryTotals, AnEmptyMonthHasNoneAndNeedsNoMemory) {
  CategoryTotals totals;
  NoPsram none;
  ASSERT_TRUE(categoryTotals({}, tasks::dayOfCivil(2026, 12, 1), 31, totals));
  EXPECT_TRUE(totals.empty());
}

TEST(CategoryTotals, BuildingAgainReplacesTheOldTotals) {
  const std::vector<Expense> items = {spent(2026, 12, 1, 100, "Fun")};
  CategoryTotals totals;
  ASSERT_TRUE(categoryTotals(items, tasks::dayOfCivil(2026, 12, 1), 31, totals));
  ASSERT_TRUE(categoryTotals({}, tasks::dayOfCivil(2026, 12, 1), 31, totals));
  EXPECT_TRUE(totals.empty());
}

TEST(CategoryTotals, ManyCategoriesAllCount) {
  std::vector<Expense> items;
  for (int i = 0; i < 20; ++i) {
    const std::string name = "Cat" + std::to_string(i);
    items.push_back(spent(2026, 12, 1, 100 + i, name.c_str()));
  }
  CategoryTotals totals;
  ASSERT_TRUE(categoryTotals(items, tasks::dayOfCivil(2026, 12, 1), 31, totals));
  ASSERT_EQ(totals.size(), 20u);
  EXPECT_EQ(totals[0].amount, 119);
  EXPECT_EQ(totals[19].amount, 100);
}

TEST(CategoryTotals, FailsCleanlyWhenPsramIsGone) {
  const std::vector<Expense> items = {spent(2026, 12, 1, 100, "Fun")};
  CategoryTotals totals;
  {
    NoPsram none;
    EXPECT_FALSE(categoryTotals(items, tasks::dayOfCivil(2026, 12, 1), 31, totals));
  }
  EXPECT_TRUE(totals.empty());
}

TEST(DaysElapsed, UpToTodayInTheCurrentMonth) {
  const int64_t today = tasks::dayOfCivil(2026, 12, 9);
  EXPECT_EQ(daysElapsed(2026, 12, today), 9);
}

TEST(DaysElapsed, TheWholeOfAnEarlierMonth) {
  const int64_t today = tasks::dayOfCivil(2026, 12, 9);
  EXPECT_EQ(daysElapsed(2026, 11, today), 30);
  EXPECT_EQ(daysElapsed(2026, 2, today), 28);
  EXPECT_EQ(daysElapsed(2025, 12, today), 31);
}

TEST(DaysElapsed, NoneInALaterMonth) { EXPECT_EQ(daysElapsed(2027, 1, tasks::dayOfCivil(2026, 12, 9)), 0); }

TEST(PerDay, AveragesOverTheDaysElapsedAndRoundsDown) {
  EXPECT_EQ(perDay(900000, 9), 100000);
  EXPECT_EQ(perDay(1000, 3), 333);
  EXPECT_EQ(perDay(5000, 0), 0);
  EXPECT_EQ(perDay(0, 9), 0);
}

TEST(PercentOfLast, ComparesWithLastMonthRounded) {
  EXPECT_EQ(percentOfLast(2140000, 2140000), 100);
  EXPECT_EQ(percentOfLast(1000, 3000), 33);
  EXPECT_EQ(percentOfLast(2000, 3000), 67);
  EXPECT_EQ(percentOfLast(6000, 3000), 200);
  EXPECT_EQ(percentOfLast(0, 3000), 0);
}

TEST(PercentOfLast, LeftOutWhenLastMonthHasNoExpenses) {
  EXPECT_EQ(percentOfLast(1000, 0), -1);
  EXPECT_EQ(percentOfLast(0, 0), -1);
}

TEST(CategoryPages, RowsLeaveALineForTheMoreMarkerOnlyWhenPaging) {
  EXPECT_EQ(categoryPageRows(5, 6), 5);
  EXPECT_EQ(categoryPageRows(6, 6), 6);
  EXPECT_EQ(categoryPageRows(7, 6), 5);
  EXPECT_EQ(categoryPageRows(7, 1), 1);
  EXPECT_EQ(categoryPageRows(7, 0), 1);
  EXPECT_EQ(categoryPageRows(0, 6), 1);
}

TEST(CategoryPages, PagesWrapAtBothEnds) {
  EXPECT_EQ(categoryPageStart(0, 12, 5, 1), 5);
  EXPECT_EQ(categoryPageStart(5, 12, 5, 1), 10);
  EXPECT_EQ(categoryPageStart(10, 12, 5, 1), 0);
  EXPECT_EQ(categoryPageStart(0, 12, 5, -1), 10);
  EXPECT_EQ(categoryPageStart(5, 12, 5, -1), 0);
  EXPECT_EQ(categoryPageStart(0, 4, 5, 1), 0);  // one page: nothing to move
  EXPECT_EQ(categoryPageStart(0, 0, 5, 1), 0);
}

namespace {
// n Categories "C0".. with amounts n*10, (n-1)*10, ... 10 (biggest first).
CategoryTotals manyCategories(int n) {
  CategoryTotals totals;
  for (int i = 0; i < n; ++i) {
    CategoryTotal c;
    std::snprintf(c.name, sizeof(c.name), "C%d", i);
    c.amount = static_cast<int64_t>(n - i) * 10;
    totals.push_back(c);
  }
  return totals;
}

int64_t sumOf(const CategoryTotals& totals) {
  int64_t sum = 0;
  for (const CategoryTotal& c : totals) sum += c.amount;
  return sum;
}

int64_t shownAndFolded(const CategoryTotals& totals, const CategoryFold& fold) {
  int64_t sum = fold.foldedAmount;
  for (int i = 0; i < fold.shown; ++i) sum += totals[static_cast<size_t>(i)].amount;
  return sum;
}
}  // namespace

TEST(FoldCategories, AllFitFoldsNothing) {
  const CategoryTotals totals = manyCategories(5);
  for (const int fit : {5, 6, 20}) {
    const CategoryFold fold = foldCategories(totals, fit, false);
    EXPECT_EQ(fold.shown, 5);
    EXPECT_EQ(fold.foldedCount, 0);
    EXPECT_EQ(fold.foldedAmount, 0);
  }
}

TEST(FoldCategories, OverflowFoldsTheTailAndKeepsTheTotal) {
  const CategoryTotals totals = manyCategories(12);
  const CategoryFold fold = foldCategories(totals, 6, false);
  EXPECT_EQ(fold.shown, 5);  // the last row is the fold
  EXPECT_EQ(fold.foldedCount, 7);
  EXPECT_EQ(fold.foldedAmount, 70 + 60 + 50 + 40 + 30 + 20 + 10);
  EXPECT_EQ(shownAndFolded(totals, fold), sumOf(totals));
}

TEST(FoldCategories, OneOverTheFitFoldsTwo) {
  const CategoryTotals totals = manyCategories(6);
  const CategoryFold fold = foldCategories(totals, 5, false);
  EXPECT_EQ(fold.shown, 4);
  EXPECT_EQ(fold.foldedCount, 2);
  EXPECT_EQ(shownAndFolded(totals, fold), sumOf(totals));
}

TEST(FoldCategories, FitOfOneShowsTheBiggestAndFoldsTheRest) {
  const CategoryTotals totals = manyCategories(4);
  const CategoryFold fold = foldCategories(totals, 1, false);
  EXPECT_EQ(fold.shown, 1);
  EXPECT_EQ(fold.foldedCount, 3);
  EXPECT_EQ(shownAndFolded(totals, fold), sumOf(totals));
}

TEST(FoldCategories, FitOfZeroShowsAndFoldsNothing) {
  const CategoryFold fold = foldCategories(manyCategories(4), 0, false);
  EXPECT_EQ(fold.shown, 0);
  EXPECT_EQ(fold.foldedCount, 0);
  EXPECT_EQ(fold.foldedAmount, 0);
}

TEST(FoldCategories, EmptyMonthShowsAndFoldsNothing) {
  const CategoryTotals none;
  const CategoryFold fold = foldCategories(none, 6, false);
  EXPECT_EQ(fold.shown, 0);
  EXPECT_EQ(fold.foldedCount, 0);
  EXPECT_EQ(fold.foldedAmount, 0);
}

TEST(FoldCategories, SingleCategoryIsNeverFolded) {
  const CategoryTotals totals = manyCategories(1);
  for (const int fit : {1, 2, 6}) {
    const CategoryFold fold = foldCategories(totals, fit, false);
    EXPECT_EQ(fold.shown, 1);
    EXPECT_EQ(fold.foldedCount, 0);
  }
}

TEST(FoldCategories, ExpandedNeverFolds) {
  const CategoryTotals totals = manyCategories(12);
  for (const int fit : {1, 6, 12, 20}) {
    const CategoryFold fold = foldCategories(totals, fit, true);
    EXPECT_EQ(fold.shown, 12);
    EXPECT_EQ(fold.foldedCount, 0);
    EXPECT_EQ(fold.foldedAmount, 0);
  }
}

TEST(ExpandedStep, FitsBesideTheCardsKeepsThem) {
  EXPECT_EQ(expandedStep(5, 6, 14), ExpandedStep::CardsKept);
  EXPECT_EQ(expandedStep(6, 6, 14), ExpandedStep::CardsKept);
  EXPECT_EQ(expandedStep(1, 1, 14), ExpandedStep::CardsKept);
}

TEST(ExpandedStep, TooManyForTheCardsHidesThem) {
  EXPECT_EQ(expandedStep(7, 6, 14), ExpandedStep::CardsHidden);
  EXPECT_EQ(expandedStep(12, 6, 14), ExpandedStep::CardsHidden);
  EXPECT_EQ(expandedStep(14, 6, 14), ExpandedStep::CardsHidden);
}

TEST(ExpandedStep, TooManyForTheScreenPages) {
  EXPECT_EQ(expandedStep(15, 6, 14), ExpandedStep::Paged);
  EXPECT_EQ(expandedStep(24, 6, 14), ExpandedStep::Paged);
}

TEST(ExpandedStep, NothingFitsPagesAndAnEmptyMonthKeepsTheCards) {
  EXPECT_EQ(expandedStep(3, 0, 0), ExpandedStep::Paged);
  EXPECT_EQ(expandedStep(0, 0, 0), ExpandedStep::CardsKept);
}

TEST(PercentOfLast, HugeRatioStaysWide) {
  const int64_t percent = percentOfLast(30000000, 1);
  static_assert(std::is_same_v<decltype(percentOfLast(1, 1)), int64_t>);
  EXPECT_EQ(percent, 3000000000LL);
  EXPECT_EQ(percentOfLast(kMaxAmount * 31, kMaxAmount * 31), 100);  // largest amounts do not overflow
}

TEST(SharePercent, RoundsAndHandlesAnEmptyTotal) {
  EXPECT_EQ(sharePercent(1, 3), 33);
  EXPECT_EQ(sharePercent(2, 3), 67);
  EXPECT_EQ(sharePercent(5, 5), 100);
  EXPECT_EQ(sharePercent(5, 0), 0);
}

TEST(BiggestDay, IsTheDayOfTheMonthWithTheMostSpend) {
  const std::vector<Expense> items = {spent(2026, 12, 3, 100), spent(2026, 12, 8, 70), spent(2026, 12, 8, 80)};
  MonthSpend spend;
  spend.build(items, tasks::dayOfCivil(2026, 12, 1), 31);
  EXPECT_EQ(spend.biggestDay(), 8);
  EXPECT_EQ(spend.biggest(), 150);
}

TEST(BiggestDay, TheEarlierDayWinsATieAndAnEmptyMonthHasNone) {
  const std::vector<Expense> items = {spent(2026, 12, 20, 100), spent(2026, 12, 4, 100)};
  MonthSpend spend;
  spend.build(items, tasks::dayOfCivil(2026, 12, 1), 31);
  EXPECT_EQ(spend.biggestDay(), 4);
  spend.build({}, tasks::dayOfCivil(2026, 12, 1), 31);
  EXPECT_EQ(spend.biggestDay(), 0);
}

TEST(CountIn, CountsTheMonthsExpensesOnly) {
  const std::vector<Expense> items = {spent(2026, 11, 30, 1), spent(2026, 12, 1, 1), spent(2026, 12, 31, 1),
                                      spent(2027, 1, 1, 1)};
  EXPECT_EQ(countIn(items, tasks::dayOfCivil(2026, 12, 1), 31), 2);
  EXPECT_EQ(countIn({}, tasks::dayOfCivil(2026, 12, 1), 31), 0);
}

TEST(DayBarHeight, ScalesEachDayToTheBiggestDay) {
  EXPECT_EQ(dayBarHeight(100, 100, 120), 120);
  EXPECT_EQ(dayBarHeight(50, 100, 120), 60);
  EXPECT_EQ(dayBarHeight(1, 3, 120), 40);
  EXPECT_EQ(dayBarHeight(200, 100, 120), 120);                          // never taller than the chart
  EXPECT_EQ(dayBarHeight(kMaxAmount * 31, kMaxAmount * 31, 120), 120);  // largest amounts do not overflow
  EXPECT_EQ(dayBarHeight(kMaxAmount, kMaxAmount * 31, 120), 3);
}

TEST(DayBarHeight, NoSpendOrNoScaleDrawsNothing) {
  EXPECT_EQ(dayBarHeight(0, 100, 120), 0);
  EXPECT_EQ(dayBarHeight(0, 0, 120), 0);   // an empty month
  EXPECT_EQ(dayBarHeight(50, 0, 120), 0);  // no divide by zero
  EXPECT_EQ(dayBarHeight(50, -5, 120), 0);
  EXPECT_EQ(dayBarHeight(50, 100, 0), 0);
}

TEST(DayColumnStart, SpansTheWidthForEveryMonthLength) {
  for (const int days : {28, 30, 31}) {
    EXPECT_EQ(dayColumnStart(0, days, 300), 0);
    EXPECT_EQ(dayColumnStart(days, days, 300), 300);
    for (int i = 0; i < days; ++i) EXPECT_GT(dayColumnStart(i + 1, days, 300), dayColumnStart(i, days, 300));
  }
  EXPECT_EQ(dayColumnStart(0, 0, 300), 0);  // no divide by zero on an empty chart
  EXPECT_EQ(dayColumnStart(3, 31, 0), 0);
}

TEST(CategoryTotals, SumsOnlyTheSelectedCurrency) {
  const std::vector<Expense> items = {spentIn("USD", 1, 450, "Food"), spentIn("USD", 2, 300, "Food"),
                                      spentIn("IDR", 3, 90000, "Food"), spentIn("EUR", 4, 100, "Fun"),
                                      spentIn("USD", 5, 50, "Fun")};
  CategoryTotals totals;
  ASSERT_TRUE(categoryTotals(items, tasks::dayOfCivil(2026, 12, 1), 31, totals, "USD"));
  ASSERT_EQ(totals.size(), 2u);
  EXPECT_STREQ(totals[0].name, "Food");
  EXPECT_EQ(totals[0].amount, 750);
  EXPECT_STREQ(totals[1].name, "Fun");
  EXPECT_EQ(totals[1].amount, 50);
  EXPECT_EQ(countIn(items, tasks::dayOfCivil(2026, 12, 1), 31), 5);
  EXPECT_EQ(countOtherIn(items, tasks::dayOfCivil(2026, 12, 1), 31, "USD"), 2);
  EXPECT_EQ(countOtherIn(items, tasks::dayOfCivil(2026, 12, 1), 31), 4);  // default IDR: the 3 USD and 1 EUR
  EXPECT_EQ(countOtherIn(items, tasks::dayOfCivil(2027, 1, 1), 31, "USD"), 0);
}
