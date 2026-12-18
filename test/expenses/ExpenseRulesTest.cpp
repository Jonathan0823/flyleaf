#include <gtest/gtest.h>

#include <cstring>
#include <vector>

#include "ExpenseRules.h"
#include "records/JsonLine.h"
#include "tasks/TaskRules.h"

using namespace expenses;

namespace {
constexpr int64_t kNow = 1'790'000'000;  // 2026-09-21
const std::string kId = "0123456789ABCDEF";
}  // namespace

TEST(ExpenseLine, BuildsTheDocumentedLineAndReadsItBack) {
  const int64_t day = tasks::dayOfCivil(2026, 9, 21);
  const std::string line = newExpenseLine(kId, kNow, 25000, "Food", "lunch", kNow, day);
  EXPECT_EQ(line,
            "{\"id\":\"0123456789ABCDEF\",\"t\":\"expense\",\"v\":1,\"c\":1790000000,\"u\":1790000000,"
            "\"rev\":1,\"amount\":25000,\"cur\":\"IDR\",\"cat\":\"Food\",\"note\":\"lunch\",\"at\":1790000000,"
            "\"day\":\"2026-09-21\"}");
  Expense e;
  ASSERT_TRUE(parseExpense(line, e));
  EXPECT_EQ(std::string(e.id), kId);
  EXPECT_EQ(e.amount, 25000);
  EXPECT_EQ(std::string(e.category.c_str()), "Food");
  EXPECT_EQ(std::string(e.note.c_str()), "lunch");
  EXPECT_EQ(e.at, kNow);
  EXPECT_EQ(e.day, day);
}

TEST(ExpenseLine, AnEmptyNoteIsLeftOut) {
  const std::string line = newExpenseLine(kId, kNow, 1, "Food", "", kNow, 20000);
  EXPECT_EQ(line.find("\"note\""), std::string::npos);
  Expense e;
  ASSERT_TRUE(parseExpense(line, e));
  EXPECT_TRUE(e.note.empty());
}

TEST(ExpenseLine, RejectsLinesThatAreNotValidExpenses) {
  Expense e;
  EXPECT_FALSE(parseExpense("{\"id\":\"0123456789ABCDEF\",\"t\":\"task\",\"v\":1,\"c\":1,\"u\":1}", e));
  EXPECT_FALSE(parseExpense(newExpenseLine(kId, kNow, 0, "Food", "", kNow, 20000), e));
  EXPECT_FALSE(parseExpense("not json", e));
}

TEST(ExpenseAmount, AcceptsOneToNineHundredNinetyNineMillion) {
  EXPECT_FALSE(amountValid(0));
  EXPECT_TRUE(amountValid(1));
  EXPECT_TRUE(amountValid(999'999'999));
  EXPECT_FALSE(amountValid(1'000'000'000));
  EXPECT_FALSE(amountValid(-5));
}

TEST(ExpenseText, CategoryIsCutAt24BytesOnACharacterBoundary) {
  // 11 two-byte characters = 22 bytes, then one more fits at 24, a three-byte one would cross it.
  std::string name;
  for (int i = 0; i < 11; ++i) name += "\xC3\xA9";  // e acute
  name += "\xE2\x82\xAC";                           // euro sign: bytes 23..25
  const std::string cut = cleanCategory(name);
  EXPECT_EQ(cut.size(), 22u);
  EXPECT_EQ(cleanCategory(std::string(30, 'a')).size(), 24u);
}

TEST(ExpenseText, NoteIsCutAt80BytesAndTrimmed) {
  EXPECT_EQ(cleanNote("  lunch  "), "lunch");
  EXPECT_EQ(cleanNote(std::string(100, 'x')).size(), 80u);
  std::string note(79, 'x');
  note += "\xC3\xA9";  // second byte would be the 81st
  EXPECT_EQ(cleanNote(note).size(), 79u);
}

TEST(ExpenseDay, NotInTheFutureAndNotMoreThanTwelveMonthsBack) {
  const int64_t today = tasks::dayOfCivil(2026, 9, 21);
  EXPECT_EQ(checkDay(today, today), DayCheck::Ok);
  EXPECT_EQ(checkDay(today - 1, today), DayCheck::Ok);
  EXPECT_EQ(checkDay(today + 1, today), DayCheck::Future);
  EXPECT_EQ(checkDay(tasks::dayOfCivil(2025, 9, 21), today), DayCheck::Ok);
  EXPECT_EQ(checkDay(tasks::dayOfCivil(2025, 9, 20), today), DayCheck::TooOld);
  // 29 Feb: twelve months back lands on 28 Feb.
  const int64_t leap = tasks::dayOfCivil(2028, 2, 29);
  EXPECT_EQ(checkDay(tasks::dayOfCivil(2027, 2, 28), leap), DayCheck::Ok);
  EXPECT_EQ(checkDay(tasks::dayOfCivil(2027, 2, 27), leap), DayCheck::TooOld);
}

TEST(ExpenseDay, LimitsHoldOnTheLastDayOfAMonth) {
  const int64_t oct31 = tasks::dayOfCivil(2026, 10, 31);
  EXPECT_EQ(checkDay(oct31, oct31), DayCheck::Ok);
  EXPECT_EQ(checkDay(oct31 + 1, oct31), DayCheck::Future);  // 1 November
  EXPECT_EQ(checkDay(tasks::dayOfCivil(2025, 10, 31), oct31), DayCheck::Ok);
  EXPECT_EQ(checkDay(tasks::dayOfCivil(2025, 10, 30), oct31), DayCheck::TooOld);
  // The day after a 31st is the 1st: twelve months back is the 1st too.
  const int64_t nov1 = tasks::dayOfCivil(2026, 11, 1);
  EXPECT_EQ(checkDay(tasks::dayOfCivil(2025, 11, 1), nov1), DayCheck::Ok);
  EXPECT_EQ(checkDay(tasks::dayOfCivil(2025, 10, 31), nov1), DayCheck::TooOld);
  // 31 March a year after a 28-day February.
  const int64_t mar31 = tasks::dayOfCivil(2026, 3, 31);
  EXPECT_EQ(checkDay(tasks::dayOfCivil(2025, 3, 31), mar31), DayCheck::Ok);
  EXPECT_EQ(checkDay(tasks::dayOfCivil(2025, 3, 30), mar31), DayCheck::TooOld);
}

TEST(ExpenseFormat, ShowsRupiahWithDotSeparators) {
  EXPECT_EQ(formatAmount(0, "IDR"), "Rp 0");
  EXPECT_EQ(formatAmount(999, "IDR"), "Rp 999");
  EXPECT_EQ(formatAmount(25000, "IDR"), "Rp 25.000");
  EXPECT_EQ(formatAmount(1'234'567, "IDR"), "Rp 1.234.567");
  EXPECT_EQ(formatAmount(999'999'999, "IDR"), "Rp 999.999.999");
}

TEST(ExpenseTotals, SumTheMonthAndOneDay) {
  std::vector<Expense> list(3);
  list[0].amount = 25000;
  list[0].day = 100;
  list[1].amount = 10000;
  list[1].day = 100;
  list[2].amount = 5000;
  list[2].day = 99;
  EXPECT_EQ(monthTotal(list), 40000);
  EXPECT_EQ(dayTotal(list, 100), 35000);
  EXPECT_EQ(dayTotal(list, 98), 0);
}

TEST(ExpenseLine, SavesAndReadsBackTheCurrency) {
  const int64_t day = tasks::dayOfCivil(2026, 9, 21);
  const std::string line = newExpenseLine(kId, kNow, 450, "Food", "", kNow, day, "USD");
  EXPECT_NE(line.find("\"amount\":450,\"cur\":\"USD\""), std::string::npos) << line;
  Expense e;
  ASSERT_TRUE(parseExpense(line, e));
  EXPECT_EQ(e.amount, 450);
  EXPECT_STREQ(e.cur, "USD");
}

TEST(ExpenseLine, ARecordWithoutACurrencyReadsAsIdr) {
  Expense e;
  ASSERT_TRUE(parseExpense(
      "{\"id\":\"0123456789ABCDEF\",\"t\":\"expense\",\"v\":1,\"c\":1,\"u\":1,\"amount\":5,\"cat\":\"Food\",\"at\":1,"
      "\"day\":\"2026-09-21\"}",
      e));
  EXPECT_STREQ(e.cur, "IDR");
  EXPECT_STREQ(Expense{}.cur, "IDR");
}

TEST(ExpenseLine, ACurrencyNotInTheTableIsKept) {
  const std::string line = newExpenseLine(kId, kNow, 1234, "Food", "", kNow, tasks::dayOfCivil(2026, 9, 21), "XYZ");
  Expense e;
  ASSERT_TRUE(parseExpense(line, e));
  EXPECT_STREQ(e.cur, "XYZ");
  EXPECT_EQ(formatAmount(e.amount, e.cur), "XYZ 1234");
  EXPECT_TRUE(parseExpense(
      "{\"id\":\"0123456789ABCDEF\",\"t\":\"expense\",\"v\":1,\"c\":1,\"u\":1,\"amount\":5,\"cur\":\"\",\"cat\":\"F\","
      "\"at\":1,\"day\":\"2026-09-21\"}",
      e));
  EXPECT_STREQ(e.cur, "IDR");  // an unusable "cur" reads as the default
  EXPECT_EQ(withoutText(Expense{}).cur[0], 'I');
}

TEST(ExpenseLine, ABadCurrencyArgumentIsWrittenAsIdr) {
  const std::string line = newExpenseLine(kId, kNow, 5, "Food", "", kNow, tasks::dayOfCivil(2026, 9, 21), "a\"b");
  EXPECT_NE(line.find("\"cur\":\"IDR\""), std::string::npos);
}

TEST(ExpenseTotals, OnlyTheSelectedCurrencyIsCounted) {
  std::vector<Expense> list(4);
  list[0].amount = 25000;  // IDR
  list[0].day = 100;
  list[1].amount = 450;
  list[1].day = 100;
  std::strcpy(list[1].cur, "USD");
  list[2].amount = 900;
  list[2].day = 99;
  std::strcpy(list[2].cur, "USD");
  list[3].amount = 10000;
  list[3].day = 100;
  EXPECT_EQ(monthTotal(list), 35000);
  EXPECT_EQ(monthTotal(list, "USD"), 1350);
  EXPECT_EQ(monthTotal(list, "EUR"), 0);
  EXPECT_EQ(dayTotal(list, 100), 35000);
  EXPECT_EQ(dayTotal(list, 100, "USD"), 450);
  EXPECT_EQ(dayTotal(list, 99), 0);
  EXPECT_EQ(countOtherCurrency(list), 2);
  EXPECT_EQ(countOtherCurrency(list, "USD"), 2);
  EXPECT_EQ(countOtherCurrency(list, "EUR"), 4);
  EXPECT_EQ(countOtherCurrency({}, "USD"), 0);
}

namespace {
Expense made(const char* id, const char* category, const char* note, int64_t day, int64_t at) {
  Expense e;
  const std::string line = newExpenseLine(id, at, 1000, category, note, at, day);
  EXPECT_TRUE(parseExpense(line, e));
  return e;
}
}  // namespace

TEST(RecentNotes, MostRecentFirstByDayThenSaveTime) {
  std::vector<Expense> all;
  all.push_back(made("0000000000000001", "Food", "old", 100, 5000));
  all.push_back(made("0000000000000002", "Food", "newest", 102, 1000));
  all.push_back(made("0000000000000003", "Food", "middle", 101, 9000));
  const auto notes = recentNotes(all, "Food", 8);
  ASSERT_EQ(notes.size(), 3u);
  EXPECT_EQ(notes[0], "newest");
  EXPECT_EQ(notes[1], "middle");
  EXPECT_EQ(notes[2], "old");
}

TEST(RecentNotes, ASameDayTieGoesToTheLaterSave) {
  std::vector<Expense> all;
  all.push_back(made("0000000000000001", "Food", "early", 100, 1000));
  all.push_back(made("0000000000000002", "Food", "late", 100, 2000));
  const auto notes = recentNotes(all, "Food", 8);
  ASSERT_EQ(notes.size(), 2u);
  EXPECT_EQ(notes[0], "late");
  EXPECT_EQ(notes[1], "early");
}

TEST(RecentNotes, DuplicatesKeepOnlyTheMostRecentPlaceAndCompareExactly) {
  std::vector<Expense> all;
  all.push_back(made("0000000000000001", "Food", "lunch", 100, 1000));
  all.push_back(made("0000000000000002", "Food", "Lunch", 101, 1000));
  all.push_back(made("0000000000000003", "Food", "lunch", 102, 1000));
  const auto notes = recentNotes(all, "Food", 8);
  ASSERT_EQ(notes.size(), 2u);
  EXPECT_EQ(notes[0], "lunch");
  EXPECT_EQ(notes[1], "Lunch");
}

TEST(RecentNotes, EmptyNotesAreSkipped) {
  std::vector<Expense> all;
  all.push_back(made("0000000000000001", "Food", "", 101, 1000));
  all.push_back(made("0000000000000002", "Food", "lunch", 100, 1000));
  const auto notes = recentNotes(all, "Food", 8);
  ASSERT_EQ(notes.size(), 1u);
  EXPECT_EQ(notes[0], "lunch");
}

TEST(RecentNotes, OnlyTheAskedCategoryCounts) {
  std::vector<Expense> all;
  all.push_back(made("0000000000000001", "Food", "lunch", 100, 1000));
  all.push_back(made("0000000000000002", "Transport", "petrol", 101, 1000));
  all.push_back(made("0000000000000003", "food", "other case", 102, 1000));
  const auto notes = recentNotes(all, "Food", 8);
  ASSERT_EQ(notes.size(), 1u);
  EXPECT_EQ(notes[0], "lunch");
  EXPECT_TRUE(recentNotes(all, "Health", 8).empty());
}

TEST(RecentNotes, TheLimitKeepsTheMostRecent) {
  std::vector<Expense> all;
  for (int i = 0; i < 5; ++i) {
    const std::string id = "000000000000000" + std::to_string(i);
    all.push_back(made(id.c_str(), "Food", ("note" + std::to_string(i)).c_str(), 100 + i, 1000));
  }
  const auto notes = recentNotes(all, "Food", 2);
  ASSERT_EQ(notes.size(), 2u);
  EXPECT_EQ(notes[0], "note4");
  EXPECT_EQ(notes[1], "note3");
  EXPECT_TRUE(recentNotes(all, "Food", 0).empty());
}

TEST(RecentNotes, NeedsNoAllocationSoLowMemoryCannotFailIt) {
  std::vector<Expense> all;
  all.push_back(made("0000000000000001", "Food", "lunch", 100, 1000));
  all.push_back(made("0000000000000002", "Food", "dinner", 101, 1000));
  records::psram::hostAllocBudget() = 0;  // every later allocation fails
  const auto notes = recentNotes(all, "Food", 8);
  records::psram::hostAllocBudget() = -1;
  ASSERT_EQ(notes.size(), 2u);
  EXPECT_EQ(notes[0], "dinner");
  EXPECT_EQ(notes[1], "lunch");
}

TEST(RecentNotes, ALongNoteIsCutAtACharacterBoundary) {
  std::vector<Expense> all;
  std::string longNote(kMaxNoteBytes - 1, 'a');
  longNote += "\xC3\xA9";  // an e-acute straddling the limit
  all.push_back(made("0000000000000001", "Food", longNote.c_str(), 100, 1000));
  const auto notes = recentNotes(all, "Food", 8);
  ASSERT_EQ(notes.size(), 1u);
  EXPECT_EQ(notes[0].size(), kMaxNoteBytes - 1);
}

TEST(RecentNotes, NoExpensesGiveNoNotes) { EXPECT_TRUE(recentNotes(std::span<const Expense>{}, "Food", 8).empty()); }
