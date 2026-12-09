#include <gtest/gtest.h>

#include "ExpenseLog.h"
#include "FakeRecordIo.h"
#include "tasks/TaskRules.h"

using namespace expenses;
using R = ExpenseLog::Result;

namespace {
constexpr int64_t kNow = 1'790'000'000;  // 2026-09-21 14:13 UTC
tasks::DayContext ctxAt(int64_t now) { return tasks::makeDayContext(now, 7 * 3600); }  // UTC+7
}  // namespace

TEST(ExpenseLog, AnExpenseSavedNowSurvivesARestartWithoutDuplicates) {
  FakeRecordIo io;
  {
    ExpenseLog log(io);
    ASSERT_EQ(log.add(ctxAt(kNow), 25000, "Food", "lunch", 1), R::Ok);
  }
  ExpenseLog again(io);
  MonthExpenses month;
  ASSERT_TRUE(again.load(2026, 9, month));
  ASSERT_EQ(month.items.size(), 1u);
  EXPECT_EQ(month.items[0].amount, 25000);
  EXPECT_EQ(std::string(month.items[0].category.c_str()), "Food");
  EXPECT_EQ(month.items[0].at, kNow);
  EXPECT_EQ(month.items[0].day, ctxAt(kNow).today);
  ASSERT_EQ(io.files.count("/.flyleaf/expenses/2026-09.jsonl"), 1u);
}

TEST(ExpenseLog, TheMonthComesFromTheLocalDayNotTheUtcMonth) {
  FakeRecordIo io;
  ExpenseLog log(io);
  // 2026-09-30 20:00 UTC is already 1 October in UTC+7.
  const int64_t late = tasks::dayOfCivil(2026, 9, 30) * 86400 + 20 * 3600;
  ASSERT_EQ(log.add(ctxAt(late), 5000, "Fun", "", 2), R::Ok);
  EXPECT_EQ(io.files.count("/.flyleaf/expenses/2026-10.jsonl"), 1u);
  EXPECT_EQ(io.files.count("/.flyleaf/expenses/2026-09.jsonl"), 0u);
}

TEST(ExpenseLog, ShowsOneMonthNewestFirstAndOnlyThatMonth) {
  FakeRecordIo io;
  ExpenseLog log(io);
  ASSERT_EQ(log.add(ctxAt(kNow), 1000, "Food", "", 1), R::Ok);
  ASSERT_EQ(log.add(ctxAt(kNow + 60), 2000, "Bills", "", 2), R::Ok);
  ASSERT_EQ(log.add(ctxAt(kNow + 40 * 86400), 9000, "Other", "", 3), R::Ok);  // October
  MonthExpenses sept;
  ASSERT_TRUE(log.load(2026, 9, sept));
  ASSERT_EQ(sept.items.size(), 2u);
  EXPECT_EQ(sept.items[0].amount, 2000);
  EXPECT_EQ(sept.items[1].amount, 1000);
  MonthExpenses empty;
  ASSERT_TRUE(log.load(2026, 8, empty));
  EXPECT_TRUE(empty.items.empty());
}

TEST(ExpenseLog, ADeletedExpenseLeavesTheMonth) {
  FakeRecordIo io;
  ExpenseLog log(io);
  ASSERT_EQ(log.add(ctxAt(kNow), 1000, "Food", "", 1), R::Ok);
  std::string& file = io.files["/.flyleaf/expenses/2026-09.jsonl"];
  const std::string first = file.substr(0, file.find('\n'));
  // A tombstone line, as the later edit tickets append it: same id, "del" set.
  file += records::withDeleted(first, kNow + 5) + "\n";
  MonthExpenses month;
  ASSERT_TRUE(log.load(2026, 9, month));
  EXPECT_TRUE(month.items.empty());
}

TEST(ExpenseLog, SavesNothingWhileTheClockIsUnset) {
  FakeRecordIo io;
  ExpenseLog log(io);
  EXPECT_EQ(log.add(ctxAt(1000), 25000, "Food", "", 1), R::NoClock);
  EXPECT_TRUE(io.files.empty());
}

TEST(ExpenseLog, RefusesBadAmountsAndCategories) {
  FakeRecordIo io;
  ExpenseLog log(io);
  EXPECT_EQ(log.add(ctxAt(kNow), 0, "Food", "", 1), R::BadAmount);
  EXPECT_EQ(log.add(ctxAt(kNow), 1'000'000'000, "Food", "", 1), R::BadAmount);
  EXPECT_EQ(log.add(ctxAt(kNow), 1, "  ", "", 1), R::BadCategory);
  EXPECT_EQ(log.add(ctxAt(kNow), 999'999'999, "Food", "", 1), R::Ok);
  EXPECT_EQ(io.files.size(), 1u);
}

TEST(ExpenseLog, CutsLongCategoryAndNoteBeforeSaving) {
  FakeRecordIo io;
  ExpenseLog log(io);
  ASSERT_EQ(log.add(ctxAt(kNow), 1, std::string(40, 'c'), std::string(120, 'n'), 1), R::Ok);
  MonthExpenses month;
  ASSERT_TRUE(log.load(2026, 9, month));
  EXPECT_EQ(month.items[0].category.size(), 24u);
  EXPECT_EQ(month.items[0].note.size(), 80u);
}

TEST(ExpenseLog, ReportsAFailedWrite) {
  FakeRecordIo io;
  ExpenseLog log(io);
  io.partialWriteBytes = 10;
  EXPECT_EQ(log.add(ctxAt(kNow), 1000, "Food", "", 1), R::IoError);
  MonthExpenses month;
  ASSERT_TRUE(log.load(2026, 9, month));
  EXPECT_TRUE(month.items.empty());
}
