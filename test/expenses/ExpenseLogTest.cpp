#include <gtest/gtest.h>

#include <algorithm>
#include <cstring>

#include "ExpenseLog.h"
#include "FakeRecordIo.h"
#include "tasks/TaskRules.h"

using namespace expenses;
using R = ExpenseLog::Result;
using Edit = ExpenseLog::Edit;

namespace {
constexpr int64_t kNow = 1'790'000'000;                                                // 2026-09-21 14:13 UTC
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

TEST(ExpenseLog, TwoSavesWithTheSameRandomKeepBothExpenses) {
  FakeRecordIo io;
  ExpenseLog log(io);
  std::string first, second;
  ASSERT_EQ(log.add(ctxAt(kNow), 1000, "Food", "", 5, std::nullopt, &first), R::Ok);
  ASSERT_EQ(log.add(ctxAt(kNow), 2000, "Fun", "", 5, std::nullopt, &second), R::Ok);
  EXPECT_NE(first, second);
  MonthExpenses month;
  ASSERT_TRUE(log.load(2026, 9, month));
  EXPECT_EQ(month.items.size(), 2u);
  EXPECT_EQ(month.total(), 3000);
}

TEST(ExpenseLog, TheDayLimitsHoldAtTheEndOfAMonth) {
  FakeRecordIo io;
  ExpenseLog log(io);
  const int64_t now = tasks::dayOfCivil(2026, 8, 31) * 86400 + 5 * 3600;  // 31 Aug, noon local
  const tasks::DayContext ctx = ctxAt(now);
  EXPECT_EQ(log.add(ctx, 1000, "Food", "", 1, ctx.today + 1), R::BadDay);  // 1 September
  EXPECT_EQ(log.add(ctx, 1000, "Food", "", 2, tasks::dayOfCivil(2025, 8, 30)), R::BadDay);
  EXPECT_EQ(log.add(ctx, 1000, "Food", "", 3, tasks::dayOfCivil(2025, 8, 31)), R::Ok);
  EXPECT_EQ(io.files.count("/.flyleaf/expenses/2025-08.jsonl"), 1u);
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

// ---- Editing (#90) ----

namespace {
std::string lineOf(const FakeRecordIo& io, const char* path, size_t index) {
  const std::string& f = io.files.at(path);
  size_t start = 0;
  for (size_t i = 0; i < index; ++i) start = f.find('\n', start) + 1;
  return f.substr(start, f.find('\n', start) - start);
}
const char* kSep = "/.flyleaf/expenses/2026-09.jsonl";
const char* kAug = "/.flyleaf/expenses/2026-08.jsonl";
const char* kUnknown = ",\"src\":{\"a\":[1, 2]},\"zz\":\"x\\\\ty\"";
}  // namespace

TEST(ExpenseLogEdit, EditingAppendsALineWithTheSameIdAndTheNewestWins) {
  FakeRecordIo io;
  ExpenseLog log(io);
  ASSERT_EQ(log.add(ctxAt(kNow), 1000, "Food", "", 1), R::Ok);
  MonthExpenses m;
  ASSERT_TRUE(log.load(2026, 9, m));
  Edit change;
  change.amount = 4500;
  change.category = "Fun";
  change.note = "movie";
  ASSERT_EQ(log.edit(ctxAt(kNow + 60), m.items[0], change), R::Ok);
  MonthExpenses after;
  ASSERT_TRUE(log.load(2026, 9, after));
  ASSERT_EQ(after.items.size(), 1u);
  EXPECT_EQ(after.items[0].amount, 4500);
  EXPECT_EQ(std::string(after.items[0].category.c_str()), "Fun");
  EXPECT_EQ(std::string(after.items[0].note.c_str()), "movie");
  EXPECT_EQ(std::string(after.items[0].id), std::string(m.items[0].id));
  EXPECT_EQ(after.items[0].rev, 2u);
  EXPECT_EQ(std::count(io.files[kSep].begin(), io.files[kSep].end(), '\n'), 2);
}

TEST(ExpenseLogEdit, NewLinesStartAtRevOneAndEachChangeRaisesIt) {
  FakeRecordIo io;
  ExpenseLog log(io);
  ASSERT_EQ(log.add(ctxAt(kNow), 1000, "Food", "", 1), R::Ok);
  EXPECT_NE(lineOf(io, kSep, 0).find("\"rev\":1"), std::string::npos);
  MonthExpenses m;
  ASSERT_TRUE(log.load(2026, 9, m));
  Edit change;
  change.amount = 2000;
  ASSERT_EQ(log.edit(ctxAt(kNow + 1), m.items[0], change), R::Ok);
  ASSERT_TRUE(log.load(2026, 9, m));
  change.amount = 3000;
  ASSERT_EQ(log.edit(ctxAt(kNow + 2), m.items[0], change), R::Ok);
  EXPECT_NE(lineOf(io, kSep, 2).find("\"rev\":3"), std::string::npos);
}

TEST(ExpenseLogEdit, EditAndDeleteKeepUnknownFieldsByteForByte) {
  FakeRecordIo io;
  ExpenseLog log(io);
  ASSERT_EQ(log.add(ctxAt(kNow), 1000, "Food", "", 1), R::Ok);
  std::string& file = io.files[kSep];
  std::string first = file.substr(0, file.size() - 2);  // without "}\n"
  file = first + kUnknown + "}\n";
  MonthExpenses m;
  ASSERT_TRUE(log.load(2026, 9, m));
  ASSERT_EQ(m.items.size(), 1u);
  Edit change;
  change.amount = 7;
  ASSERT_EQ(log.edit(ctxAt(kNow + 1), m.items[0], change), R::Ok);
  EXPECT_NE(lineOf(io, kSep, 1).find(kUnknown), std::string::npos);
  ASSERT_TRUE(log.load(2026, 9, m));
  ASSERT_EQ(log.remove(ctxAt(kNow + 2), m.items[0]), R::Ok);
  const std::string tomb = lineOf(io, kSep, 2);
  EXPECT_NE(tomb.find(kUnknown), std::string::npos);
  EXPECT_NE(tomb.find("\"del\""), std::string::npos);
}

TEST(ExpenseLogEdit, DeleteAppendsATombstoneAndTheExpenseLeavesTheMonth) {
  FakeRecordIo io;
  ExpenseLog log(io);
  ASSERT_EQ(log.add(ctxAt(kNow), 1000, "Food", "", 1), R::Ok);
  MonthExpenses m;
  ASSERT_TRUE(log.load(2026, 9, m));
  const Expense gone = m.items[0];
  ASSERT_EQ(log.remove(ctxAt(kNow + 1), gone), R::Ok);
  ASSERT_TRUE(log.load(2026, 9, m));
  EXPECT_TRUE(m.items.empty());
  EXPECT_EQ(log.remove(ctxAt(kNow + 2), gone), R::NotFound);
}

TEST(ExpenseLogEdit, MovingToAnotherMonthKeepsTheIdAndTheOldMonthReadsWithoutIt) {
  FakeRecordIo io;
  ExpenseLog log(io);
  const tasks::DayContext first = ctxAt(tasks::dayOfCivil(2026, 9, 1) * 86400 + 5 * 3600);  // 1 Sep, 12:00 local
  ASSERT_EQ(log.add(first, 8000, "Food", "x", 1), R::Ok);
  MonthExpenses m;
  ASSERT_TRUE(log.load(2026, 9, m));
  ASSERT_EQ(m.items.size(), 1u);
  const std::string id = m.items[0].id;
  Edit change;
  change.day = first.today - 1;  // 31 Aug
  ASSERT_EQ(log.edit(first, m.items[0], change), R::Ok);
  MonthExpenses sep, aug;
  ASSERT_TRUE(log.load(2026, 9, sep));
  ASSERT_TRUE(log.load(2026, 8, aug));
  EXPECT_TRUE(sep.items.empty());
  ASSERT_EQ(aug.items.size(), 1u);
  EXPECT_EQ(std::string(aug.items[0].id), id);
  EXPECT_EQ(aug.items[0].day, first.today - 1);
  EXPECT_EQ(aug.items[0].rev, 2u);
  EXPECT_NE(lineOf(io, kSep, 1).find("\"del\""), std::string::npos);
  EXPECT_NE(lineOf(io, kSep, 1).find("\"rev\":2"), std::string::npos);
  EXPECT_EQ(io.files.count(kAug), 1u);
}

TEST(ExpenseLogEdit, DayLimits) {
  FakeRecordIo io;
  ExpenseLog log(io);
  ASSERT_EQ(log.add(ctxAt(kNow), 1000, "Food", "", 1), R::Ok);
  MonthExpenses m;
  ASSERT_TRUE(log.load(2026, 9, m));
  const int64_t today = ctxAt(kNow).today;
  Edit change;
  change.day = today + 1;
  EXPECT_EQ(log.edit(ctxAt(kNow), m.items[0], change), R::BadDay);
  change.day = tasks::dayOfCivil(2025, 9, 20);
  EXPECT_EQ(log.edit(ctxAt(kNow), m.items[0], change), R::BadDay);
  change.day = tasks::dayOfCivil(2025, 9, 21);
  EXPECT_EQ(log.edit(ctxAt(kNow), m.items[0], change), R::Ok);
  ASSERT_TRUE(log.load(2025, 9, m));
  ASSERT_EQ(m.items.size(), 1u);
}

TEST(ExpenseLogEdit, RefusesBadValuesAndAnUnsetClockAndWritesNothing) {
  FakeRecordIo io;
  ExpenseLog log(io);
  ASSERT_EQ(log.add(ctxAt(kNow), 1000, "Food", "", 1), R::Ok);
  MonthExpenses m;
  ASSERT_TRUE(log.load(2026, 9, m));
  const std::string before = io.files[kSep];
  Edit change;
  change.amount = 0;
  EXPECT_EQ(log.edit(ctxAt(kNow), m.items[0], change), R::BadAmount);
  change = Edit{};
  change.category = "  ";
  EXPECT_EQ(log.edit(ctxAt(kNow), m.items[0], change), R::BadCategory);
  change = Edit{};
  change.amount = 5;
  EXPECT_EQ(log.edit(ctxAt(1000), m.items[0], change), R::NoClock);
  EXPECT_EQ(log.remove(ctxAt(1000), m.items[0]), R::NoClock);
  EXPECT_EQ(io.files[kSep], before);
}

TEST(ExpenseLogEdit, ANoteIsCutOnAUtf8Boundary) {
  FakeRecordIo io;
  ExpenseLog log(io);
  ASSERT_EQ(log.add(ctxAt(kNow), 1000, "Food", "", 1), R::Ok);
  MonthExpenses m;
  ASSERT_TRUE(log.load(2026, 9, m));
  Edit change;
  change.note = std::string(79, 'a') + "\xC3\xA9";  // 81 bytes: the e-acute must go whole
  ASSERT_EQ(log.edit(ctxAt(kNow + 1), m.items[0], change), R::Ok);
  ASSERT_TRUE(log.load(2026, 9, m));
  EXPECT_EQ(m.items[0].note.size(), 79u);
}

TEST(ExpenseLogEdit, AMonthStaysGroupedByDayAfterADayEdit) {
  FakeRecordIo io;
  ExpenseLog log(io);
  ASSERT_EQ(log.add(ctxAt(kNow), 1000, "Food", "", 1), R::Ok);
  ASSERT_EQ(log.add(ctxAt(kNow + 60), 2000, "Food", "", 2), R::Ok);
  MonthExpenses m;
  ASSERT_TRUE(log.load(2026, 9, m));
  Edit change;
  change.day = ctxAt(kNow).today - 3;
  ASSERT_EQ(log.edit(ctxAt(kNow + 120), m.items[0], change), R::Ok);  // the newer one moves back
  ASSERT_TRUE(log.load(2026, 9, m));
  ASSERT_EQ(m.items.size(), 2u);
  EXPECT_EQ(m.items[0].amount, 1000);
  EXPECT_EQ(m.items[1].amount, 2000);
}

TEST(ExpenseLogEdit, AMoveIsRefusedWhenTheOldMonthCannotTakeItsTombstone) {
  FakeRecordIo io;
  ExpenseLog log(io);
  const tasks::DayContext first = ctxAt(tasks::dayOfCivil(2026, 9, 1) * 86400 + 5 * 3600);
  ASSERT_EQ(log.add(first, 8000, "Food", "x", 1), R::Ok);
  MonthExpenses m;
  ASSERT_TRUE(log.load(2026, 9, m));
  ASSERT_EQ(m.items.size(), 1u);
  std::string& sep = io.files[kSep];
  const std::string junk(999, 'j');
  while (sep.size() + junk.size() + 1 < records::MonthlyLog::kMaxFileBytes - 100) sep += junk + "\n";
  Edit change;
  change.day = first.today - 1;  // 31 Aug
  EXPECT_EQ(log.edit(first, m.items[0], change), R::TooLarge);
  EXPECT_EQ(io.files.count(kAug), 0u);  // nothing was written to the new month
}

// ---- month moves that are cut short (the move journal) ----

namespace {
const char* kJournal = "/.flyleaf/expenses/move.pending";

// An Expense on 1 Sep, moved to 31 Aug: returns its id and the context used.
std::string addOnFirstSep(FakeRecordIo& io, ExpenseLog& log, tasks::DayContext& first, MonthExpenses& m) {
  first = ctxAt(tasks::dayOfCivil(2026, 9, 1) * 86400 + 5 * 3600);
  EXPECT_EQ(log.add(first, 8000, "Food", "x", 1), R::Ok);
  EXPECT_TRUE(log.load(2026, 9, m));
  EXPECT_EQ(m.items.size(), 1u);
  (void)io;
  return m.items.empty() ? std::string() : std::string(m.items[0].id);
}
}  // namespace

TEST(ExpenseLogMove, AFinishedMoveLeavesNoJournal) {
  FakeRecordIo io;
  ExpenseLog log(io);
  tasks::DayContext first;
  MonthExpenses m;
  addOnFirstSep(io, log, first, m);
  Edit change;
  change.day = first.today - 1;
  ASSERT_EQ(log.edit(first, m.items[0], change), R::Ok);
  EXPECT_EQ(io.files.count(kJournal), 0u);
}

TEST(ExpenseLogMove, AFailedTombstoneIsFinishedLaterSoTheExpenseCountsOnce) {
  FakeRecordIo io;
  ExpenseLog log(io);
  tasks::DayContext first;
  MonthExpenses m;
  const std::string id = addOnFirstSep(io, log, first, m);
  Edit change;
  change.day = first.today - 1;  // 31 Aug
  io.appendsBeforeFailure = 1;   // the new month's line is written, the old month's tombstone fails
  ASSERT_EQ(log.edit(first, m.items[0], change), R::IoError);
  ASSERT_EQ(io.files.count(kJournal), 1u);

  // After a restart: both months still list it until the move is finished.
  ExpenseLog again(io);
  MonthExpenses sep, aug;
  ASSERT_TRUE(again.load(2026, 9, sep));
  EXPECT_EQ(sep.items.size(), 1u);
  ASSERT_EQ(again.resumeMove(), R::Ok);
  EXPECT_EQ(io.files.count(kJournal), 0u);
  ASSERT_TRUE(again.load(2026, 9, sep));
  ASSERT_TRUE(again.load(2026, 8, aug));
  EXPECT_TRUE(sep.items.empty());
  ASSERT_EQ(aug.items.size(), 1u);
  EXPECT_EQ(std::string(aug.items[0].id), id);
  // Finishing again changes nothing.
  const std::string sepFile = io.files[kSep];
  EXPECT_EQ(again.resumeMove(), R::Ok);
  EXPECT_EQ(io.files[kSep], sepFile);
}

TEST(ExpenseLogMove, TheNextEditFinishesAnInterruptedMoveFirst) {
  FakeRecordIo io;
  ExpenseLog log(io);
  tasks::DayContext first;
  MonthExpenses m;
  addOnFirstSep(io, log, first, m);
  Edit change;
  change.day = first.today - 1;
  io.appendsBeforeFailure = 1;
  ASSERT_EQ(log.edit(first, m.items[0], change), R::IoError);
  MonthExpenses aug;
  ASSERT_TRUE(log.load(2026, 8, aug));
  ASSERT_EQ(aug.items.size(), 1u);
  Edit amount;
  amount.amount = 9000;
  ASSERT_EQ(log.edit(first, aug.items[0], amount), R::Ok);
  MonthExpenses sep;
  ASSERT_TRUE(log.load(2026, 9, sep));
  EXPECT_TRUE(sep.items.empty());
  EXPECT_EQ(io.files.count(kJournal), 0u);
}

TEST(ExpenseLogMove, AJournalWhoseMoveNeverLandedKeepsTheOldCopy) {
  FakeRecordIo io;
  ExpenseLog log(io);
  tasks::DayContext first;
  MonthExpenses m;
  addOnFirstSep(io, log, first, m);
  Edit change;
  change.day = first.today - 1;
  ASSERT_EQ(log.edit(first, m.items[0], change), R::Ok);
  // Rebuild the state of a cut right after the journal was written: no August line, no tombstone yet.
  const std::string journal = "move 2026-09 2026-08\n" + lineOf(io, kSep, 1) + "\n";
  io.files.erase(kAug);
  io.files[kSep] = lineOf(io, kSep, 0) + "\n";
  io.files[kJournal] = journal;
  ASSERT_EQ(log.resumeMove(), R::Ok);
  MonthExpenses sep;
  ASSERT_TRUE(log.load(2026, 9, sep));
  EXPECT_EQ(sep.items.size(), 1u);  // nothing was lost
  EXPECT_EQ(io.files.count(kJournal), 0u);
}

TEST(ExpenseLogMove, AnOldCopyEditedSinceTheCutIsKept) {
  FakeRecordIo io;
  ExpenseLog log(io);
  tasks::DayContext first;
  MonthExpenses m;
  addOnFirstSep(io, log, first, m);
  Edit change;
  change.day = first.today - 1;
  io.appendsBeforeFailure = 1;
  ASSERT_EQ(log.edit(first, m.items[0], change), R::IoError);
  const std::string journal = io.files[kJournal];
  io.files.erase(kJournal);  // as if the old copy were edited by firmware that predates the journal
  Edit amount;
  amount.amount = 1234;
  ASSERT_EQ(log.edit(first, m.items[0], amount), R::Ok);
  io.files[kJournal] = journal;
  ASSERT_EQ(log.resumeMove(), R::Ok);
  MonthExpenses sep;
  ASSERT_TRUE(log.load(2026, 9, sep));
  ASSERT_EQ(sep.items.size(), 1u);
  EXPECT_EQ(sep.items[0].amount, 1234);
}

TEST(ExpenseLogMove, ATornJournalIsDropped) {
  FakeRecordIo io;
  ExpenseLog log(io);
  io.files[kJournal] = "move 2026-09 2026-0";
  EXPECT_EQ(log.resumeMove(), R::Ok);
  EXPECT_EQ(io.files.count(kJournal), 0u);
}

TEST(ExpenseLogMove, AMoveWhoseJournalCannotBeWrittenChangesNothing) {
  FakeRecordIo io;
  ExpenseLog log(io);
  tasks::DayContext first;
  MonthExpenses m;
  addOnFirstSep(io, log, first, m);
  Edit change;
  change.day = first.today - 1;
  io.partialWriteBytes = 5;
  EXPECT_EQ(log.edit(first, m.items[0], change), R::IoError);
  EXPECT_EQ(io.files.count(kAug), 0u);
  EXPECT_EQ(io.files.count(kJournal), 0u);
}

TEST(ExpenseLogMove, ACopyWithoutTextIsEnoughToEditAndHasNoText) {
  FakeRecordIo io;
  ExpenseLog log(io);
  tasks::DayContext first;
  MonthExpenses m;
  const std::string id = addOnFirstSep(io, log, first, m);
  const Expense plain = withoutText(m.items[0]);
  EXPECT_EQ(std::string(plain.id), id);
  EXPECT_EQ(plain.day, m.items[0].day);
  EXPECT_EQ(plain.amount, 8000);
  EXPECT_TRUE(plain.category.empty());
  EXPECT_TRUE(plain.note.empty());
  Edit amount;
  amount.amount = 7000;
  ASSERT_EQ(log.edit(first, plain, amount), R::Ok);
  ASSERT_TRUE(log.load(2026, 9, m));
  ASSERT_EQ(m.items.size(), 1u);
  EXPECT_EQ(m.items[0].amount, 7000);
  EXPECT_EQ(std::string(m.items[0].category.c_str()), "Food");  // the text was kept from the stored line
}

TEST(ExpenseLog, EachExpenseKeepsTheCurrencyItWasSavedIn) {
  FakeRecordIo io;
  ExpenseLog log(io);
  ASSERT_EQ(log.add(ctxAt(kNow), 25000, "Food", "", 1), R::Ok);
  ASSERT_EQ(log.add(ctxAt(kNow + 60), 450, "Food", "", 2, std::nullopt, nullptr, "USD"), R::Ok);
  ASSERT_EQ(log.add(ctxAt(kNow + 120), 1234, "Food", "", 3, std::nullopt, nullptr, "XYZ"), R::Ok);
  MonthExpenses month;
  ASSERT_TRUE(log.load(2026, 9, month));
  ASSERT_EQ(month.items.size(), 3u);
  EXPECT_EQ(month.total(), 25000);
  EXPECT_EQ(month.total("USD"), 450);
  EXPECT_EQ(month.total("XYZ"), 1234);
  EXPECT_EQ(month.countOther("USD"), 2);
  EXPECT_EQ(month.totalOn(ctxAt(kNow).today, "USD"), 450);
  // An edit keeps the record's own currency (and its amount stays in that currency's minor units).
  const Expense usd = *std::find_if(month.items.begin(), month.items.end(),
                                    [](const Expense& e) { return std::strcmp(e.cur, "USD") == 0; });
  Edit change;
  change.amount = 999;
  ASSERT_EQ(log.edit(ctxAt(kNow + 200), usd, change), R::Ok);
  MonthExpenses after;
  ASSERT_TRUE(log.load(2026, 9, after));
  EXPECT_EQ(after.total("USD"), 999);
  EXPECT_EQ(after.total(), 25000);
  EXPECT_EQ(after.total("XYZ"), 1234);
}

TEST(ExpenseLog, ACurrencyThatIsNotWellFormedIsRefused) {
  FakeRecordIo io;
  ExpenseLog log(io);
  EXPECT_EQ(log.add(ctxAt(kNow), 100, "Food", "", 1, std::nullopt, nullptr, ""), R::BadCurrency);
  EXPECT_EQ(log.add(ctxAt(kNow), 100, "Food", "", 1, std::nullopt, nullptr, "U\"D"), R::BadCurrency);
  MonthExpenses month;
  ASSERT_TRUE(log.load(2026, 9, month));
  EXPECT_TRUE(month.items.empty());
}

TEST(ExpenseLog, ACorrectedNoteReplacesTheOldOneAsASuggestion) {
  FakeRecordIo io;
  ExpenseLog log(io);
  ASSERT_EQ(log.add(ctxAt(kNow), 1000, "Food", "luch", 1), R::Ok);
  MonthExpenses month;
  ASSERT_TRUE(log.load(2026, 9, month));
  Edit change;
  change.note = "lunch";
  ASSERT_EQ(log.edit(ctxAt(kNow + 60), month.items[0], change), R::Ok);
  ASSERT_TRUE(log.load(2026, 9, month));
  const auto notes = recentNotes(month.items, "Food", 8);
  ASSERT_EQ(notes.size(), 1u);
  EXPECT_EQ(notes[0], "lunch");
}

TEST(ExpenseLog, AClearedNoteIsNoLongerASuggestionAndStaysCleared) {
  FakeRecordIo io;
  ExpenseLog log(io);
  ASSERT_EQ(log.add(ctxAt(kNow), 1000, "Food", "typo", 1), R::Ok);
  MonthExpenses month;
  ASSERT_TRUE(log.load(2026, 9, month));
  Edit change;
  change.note = std::string();
  ASSERT_EQ(log.edit(ctxAt(kNow + 60), month.items[0], change), R::Ok);
  ASSERT_TRUE(log.load(2026, 9, month));
  ASSERT_EQ(month.items.size(), 1u);
  EXPECT_TRUE(month.items[0].note.empty());
  EXPECT_TRUE(recentNotes(month.items, "Food", 8).empty());
}

TEST(ExpenseLog, ADeletedExpensesNoteIsNotASuggestion) {
  FakeRecordIo io;
  ExpenseLog log(io);
  ASSERT_EQ(log.add(ctxAt(kNow), 1000, "Food", "kept", 1), R::Ok);
  ASSERT_EQ(log.add(ctxAt(kNow), 1000, "Food", "gone", 2), R::Ok);
  MonthExpenses month;
  ASSERT_TRUE(log.load(2026, 9, month));
  for (const Expense& e : month.items) {
    if (std::string(e.note.c_str()) == "gone") ASSERT_EQ(log.remove(ctxAt(kNow), e), R::Ok);
  }
  ASSERT_TRUE(log.load(2026, 9, month));
  const auto notes = recentNotes(month.items, "Food", 8);
  ASSERT_EQ(notes.size(), 1u);
  EXPECT_EQ(notes[0], "kept");
}
