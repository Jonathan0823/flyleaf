#include <gtest/gtest.h>

#include <vector>

#include "FakeRecordIo.h"
#include "TickLog.h"
#include "records/RecordId.h"

using namespace habits;

namespace {
constexpr int64_t kNow = 1'790'000'000;  // 2026-09-21 UTC
const std::string kHabit = records::makeId(kNow * 1000, 11);
const std::string kOther = records::makeId(kNow * 1000, 12);

// Remembers which files were read.
struct CountingIo : FakeRecordIo {
  std::vector<std::string> reads;
  ReadResult readAll(const char* path, size_t cap, records::PsramString& out) override {
    reads.push_back(path);
    return FakeRecordIo::readAll(path, cap, out);
  }
};

int linesIn(const std::string& s) {
  int n = 0;
  for (char c : s) n += c == '\n';
  return n;
}

int64_t day(int y, int m, int d) { return tasks::dayOfCivil(y, m, d); }
}  // namespace

TEST(TickLog, TickingAddsOneLineInTheMonthOfTheDay) {
  FakeRecordIo io;
  TickLog log(io);
  MonthTicks sep;
  ASSERT_TRUE(log.load(2026, 9, sep));
  EXPECT_EQ(log.set(sep, kHabit, day(2026, 9, 20), true, false, kNow, 5), TickLog::Result::Ok);
  EXPECT_TRUE(sep.ticked(kHabit, day(2026, 9, 20)));
  ASSERT_EQ(io.files.count("/.flyleaf/ticks/2026-09.jsonl"), 1u);
  EXPECT_EQ(linesIn(io.files["/.flyleaf/ticks/2026-09.jsonl"]), 1);
}

TEST(TickLog, ATickForAnotherMonthIsRefused) {
  FakeRecordIo io;
  TickLog log(io);
  MonthTicks sep;
  ASSERT_TRUE(log.load(2026, 9, sep));
  EXPECT_EQ(log.set(sep, kHabit, day(2026, 8, 31), true, false, kNow, 5), TickLog::Result::BadDay);
  EXPECT_TRUE(io.files.empty());
}

TEST(TickLog, NothingIsRecordedWithoutAClock) {
  FakeRecordIo io;
  TickLog log(io);
  MonthTicks view;
  ASSERT_TRUE(log.load(2026, 9, view));
  EXPECT_EQ(log.set(view, kHabit, day(2026, 9, 20), true, false, 1000, 5), TickLog::Result::NoClock);
  EXPECT_TRUE(io.files.empty());
}

TEST(TickLog, TicksSurviveARestartAndAreNotDuplicated) {
  FakeRecordIo io;
  {
    TickLog log(io);
    MonthTicks view;
    ASSERT_TRUE(log.load(2026, 9, view));
    log.set(view, kHabit, day(2026, 9, 20), true, false, kNow, 5);
  }
  // A restart: everything in memory is gone, only the file remains.
  TickLog log(io);
  MonthTicks view;
  ASSERT_TRUE(log.load(2026, 9, view));
  EXPECT_TRUE(view.ticked(kHabit, day(2026, 9, 20)));
  EXPECT_EQ(log.set(view, kHabit, day(2026, 9, 20), true, true, kNow + 100, 9), TickLog::Result::Ok);
  EXPECT_EQ(linesIn(io.files["/.flyleaf/ticks/2026-09.jsonl"]), 1);
  MonthTicks again;
  ASSERT_TRUE(log.load(2026, 9, again));
  EXPECT_EQ(again.items().size(), 1u);
}

TEST(TickLog, UntickingAndTickingAgainKeepsTheSameTick) {
  FakeRecordIo io;
  TickLog log(io);
  MonthTicks view;
  ASSERT_TRUE(log.load(2026, 9, view));
  log.set(view, kHabit, day(2026, 9, 20), true, false, kNow, 5);
  log.set(view, kHabit, day(2026, 9, 20), false, false, kNow + 1, 6);
  EXPECT_FALSE(view.ticked(kHabit, day(2026, 9, 20)));
  log.set(view, kHabit, day(2026, 9, 20), true, false, kNow + 2, 7);
  EXPECT_TRUE(view.ticked(kHabit, day(2026, 9, 20)));
  EXPECT_EQ(view.items().size(), 1u);
  MonthTicks reloaded;
  ASSERT_TRUE(log.load(2026, 9, reloaded));
  EXPECT_EQ(reloaded.items().size(), 1u);
  EXPECT_TRUE(reloaded.ticked(kHabit, day(2026, 9, 20)));
}

TEST(TickLog, UntickingAnUntickedDayWritesNothing) {
  FakeRecordIo io;
  TickLog log(io);
  MonthTicks view;
  ASSERT_TRUE(log.load(2026, 9, view));
  EXPECT_EQ(log.set(view, kHabit, day(2026, 9, 20), false, false, kNow, 5), TickLog::Result::Ok);
  EXPECT_TRUE(io.files.empty());
}

TEST(TickLog, AnUndoneAutomaticTickHoldsAfterARestart) {
  FakeRecordIo io;
  {
    TickLog log(io);
    MonthTicks view;
    ASSERT_TRUE(log.load(2026, 9, view));
    log.set(view, kHabit, day(2026, 9, 20), true, true, kNow, 5);
    EXPECT_EQ(view.state(kHabit, day(2026, 9, 20)), TickState::Live);
    log.set(view, kHabit, day(2026, 9, 20), false, false, kNow + 1, 6);
    EXPECT_EQ(view.state(kHabit, day(2026, 9, 20)), TickState::UndoneAuto);
  }
  TickLog log(io);
  MonthTicks view;
  ASSERT_TRUE(log.load(2026, 9, view));
  EXPECT_EQ(view.state(kHabit, day(2026, 9, 20)), TickState::UndoneAuto);
  EXPECT_EQ(view.state(kHabit, day(2026, 9, 21)), TickState::None);  // the next Day is free
}

TEST(TickLog, AnUndoneManualTickDoesNotHold) {
  FakeRecordIo io;
  TickLog log(io);
  MonthTicks view;
  ASSERT_TRUE(log.load(2026, 9, view));
  log.set(view, kHabit, day(2026, 9, 20), true, false, kNow, 5);
  log.set(view, kHabit, day(2026, 9, 20), false, false, kNow + 1, 6);
  EXPECT_EQ(view.state(kHabit, day(2026, 9, 20)), TickState::None);
}

TEST(TickLog, HabitsDoNotShareTicks) {
  FakeRecordIo io;
  TickLog log(io);
  MonthTicks view;
  ASSERT_TRUE(log.load(2026, 9, view));
  log.set(view, kHabit, day(2026, 9, 20), true, false, kNow, 5);
  EXPECT_FALSE(view.ticked(kOther, day(2026, 9, 20)));
}

TEST(TickLog, AFailedWriteChangesNothing) {
  FakeRecordIo io;
  TickLog log(io);
  MonthTicks view;
  ASSERT_TRUE(log.load(2026, 9, view));
  io.partialWriteBytes = 10;
  EXPECT_NE(log.set(view, kHabit, day(2026, 9, 20), true, false, kNow, 5), TickLog::Result::Ok);
  EXPECT_FALSE(view.ticked(kHabit, day(2026, 9, 20)));
  EXPECT_EQ(view.items().size(), 0u);
}

TEST(TickBook, ReadsOnlyTheFilesItNeedsAndEachOnce) {
  CountingIo io;
  TickLog log(io);
  {
    MonthTicks aug, sep;
    ASSERT_TRUE(log.load(2026, 8, aug));
    ASSERT_TRUE(log.load(2026, 9, sep));
    log.set(aug, kHabit, day(2026, 8, 31), true, false, kNow, 1);
    log.set(sep, kHabit, day(2026, 9, 1), true, false, kNow, 2);
    log.set(sep, kHabit, day(2026, 9, 2), true, false, kNow, 3);
  }
  io.reads.clear();
  TickBook book(log);
  EXPECT_TRUE(book.ticked(kHabit, day(2026, 9, 2)));
  EXPECT_TRUE(book.ticked(kHabit, day(2026, 9, 1)));
  EXPECT_TRUE(book.ticked(kHabit, day(2026, 8, 31)));
  EXPECT_FALSE(book.ticked(kHabit, day(2026, 8, 30)));
  EXPECT_FALSE(book.ticked(kHabit, day(2026, 9, 3)));
  ASSERT_EQ(io.reads.size(), 2u);
  EXPECT_EQ(io.reads[0], "/.flyleaf/ticks/2026-09.jsonl");
  EXPECT_EQ(io.reads[1], "/.flyleaf/ticks/2026-08.jsonl");
}

TEST(TickBook, TheCalendarOfOneMonthReadsOnlyThatFile) {
  CountingIo io;
  TickLog log(io);
  MonthTicks view;
  ASSERT_TRUE(log.load(2026, 7, view));
  log.set(view, kHabit, day(2026, 7, 4), true, false, kNow, 1);
  io.reads.clear();
  TickBook book(log);
  for (int d = 1; d <= 31; ++d) book.ticked(kHabit, day(2026, 7, d));
  ASSERT_EQ(io.reads.size(), 1u);
  EXPECT_EQ(io.reads[0], "/.flyleaf/ticks/2026-07.jsonl");
}

TEST(TickBook, SetUpdatesWhatItShowsWithoutReadingAgain) {
  CountingIo io;
  TickLog log(io);
  TickBook book(log);
  EXPECT_FALSE(book.ticked(kHabit, day(2026, 9, 20)));
  io.reads.clear();
  EXPECT_EQ(book.set(kHabit, day(2026, 9, 20), true, false, kNow, 5), TickLog::Result::Ok);
  EXPECT_TRUE(book.ticked(kHabit, day(2026, 9, 20)));
  EXPECT_TRUE(io.reads.empty());
}

TEST(TickBook, SwapHandsOverTheMonthsLoadedInASpareBook) {
  CountingIo io;
  TickLog log(io);
  TickBook shown(log), spare(log);
  EXPECT_FALSE(shown.ticked(kHabit, day(2026, 9, 20)));
  EXPECT_EQ(spare.set(kHabit, day(2026, 8, 5), true, false, kNow, 7), TickLog::Result::Ok);
  io.reads.clear();
  shown.swap(spare);
  EXPECT_TRUE(shown.ticked(kHabit, day(2026, 8, 5)));  // from the spare's cache
  EXPECT_TRUE(io.reads.empty());
  spare.ticked(kHabit, day(2026, 8, 5));  // the spare now holds the old book, so it has to read August
  EXPECT_FALSE(io.reads.empty());
}

TEST(TickBook, NewestDayLooksAtThisAndNextMonth) {
  FakeRecordIo io;
  TickLog log(io);
  MonthTicks oct;
  ASSERT_TRUE(log.load(2026, 10, oct));
  log.set(oct, kHabit, day(2026, 10, 3), true, false, kNow, 1);
  TickBook book(log);
  EXPECT_EQ(book.newestDay(day(2026, 9, 21)), day(2026, 10, 3));
  EXPECT_EQ(book.newestDay(day(2026, 11, 2)), kNoDay);
}

TEST(TickBook, TheNewestDayIsRememberedForTheDayItWasAskedFor) {
  FakeRecordIo io;
  TickLog log(io);
  MonthTicks sep;
  ASSERT_TRUE(log.load(2026, 9, sep));
  log.set(sep, kHabit, day(2026, 9, 3), true, false, kNow, 1);
  TickBook book(log);
  EXPECT_FALSE(book.prepared(day(2026, 9, 21)));
  EXPECT_EQ(book.newestDay(day(2026, 9, 21)), day(2026, 9, 3));
  EXPECT_TRUE(book.prepared(day(2026, 9, 21)));
  EXPECT_FALSE(book.prepared(day(2026, 9, 22)));
  io.readAllCalls = 0;
  EXPECT_EQ(book.newestDay(day(2026, 9, 21)), day(2026, 9, 3));
  EXPECT_EQ(io.readAllCalls, 0);
  book.newestDay(day(2026, 9, 22));  // a new Day: read again
  EXPECT_GT(io.readAllCalls, 0);
}

TEST(TickBook, SetKeepsTheRememberedNewestDayCurrent) {
  FakeRecordIo io;
  TickLog log(io);
  TickBook book(log);
  const int64_t today = day(2026, 9, 21);
  EXPECT_EQ(book.newestDay(today), kNoDay);
  ASSERT_EQ(book.set(kHabit, day(2026, 9, 5), true, false, kNow, 1), TickLog::Result::Ok);
  EXPECT_EQ(book.newestDay(today), day(2026, 9, 5));
  ASSERT_EQ(book.set(kHabit, day(2026, 9, 2), true, false, kNow, 2), TickLog::Result::Ok);
  EXPECT_EQ(book.newestDay(today), day(2026, 9, 5));
  ASSERT_EQ(book.set(kHabit, day(2026, 8, 30), true, false, kNow, 3), TickLog::Result::Ok);  // outside the window
  EXPECT_EQ(book.newestDay(today), day(2026, 9, 5));
  ASSERT_EQ(book.set(kHabit, day(2026, 9, 5), false, false, kNow, 4), TickLog::Result::Ok);  // undone, still on file
  EXPECT_EQ(book.newestDay(today), day(2026, 9, 5));
}

TEST(TickBook, ClearAndSwapHandOverTheNewestDay) {
  FakeRecordIo io;
  TickLog log(io);
  const int64_t today = day(2026, 9, 21);
  TickBook shown(log), spare(log);
  ASSERT_EQ(spare.newestDay(today), kNoDay);
  ASSERT_EQ(spare.set(kHabit, day(2026, 9, 8), true, false, kNow, 1), TickLog::Result::Ok);
  shown.swap(spare);
  io.readAllCalls = 0;
  EXPECT_EQ(shown.newestDay(today), day(2026, 9, 8));
  EXPECT_EQ(io.readAllCalls, 0);
  // The spare now holds the old book, which never looked: it reads.
  EXPECT_EQ(spare.newestDay(today), day(2026, 9, 8));
  EXPECT_GT(io.readAllCalls, 0);
  io.files.clear();
  shown.clear();
  EXPECT_EQ(shown.newestDay(today), kNoDay);
}

TEST(TickBook, AnUnreadMonthIsNotRememberedAndTheShownMonthStays) {
  CountingIo io;
  TickLog log(io);
  TickBook book(log);
  EXPECT_FALSE(book.ticked(kHabit, day(2026, 8, 5)));  // August is shown
  io.failReads = true;
  EXPECT_EQ(book.newestDay(day(2026, 9, 21)), kNewestUnknown);
  EXPECT_FALSE(book.prepared(day(2026, 9, 21)));
  EXPECT_TRUE(book.readFailed());
  io.failReads = false;
  io.reads.clear();
  EXPECT_EQ(book.newestDay(day(2026, 9, 21)), kNoDay);  // asked again
  EXPECT_FALSE(io.reads.empty());
  io.reads.clear();
  book.ticked(kHabit, day(2026, 8, 5));
  EXPECT_TRUE(io.reads.empty());
}

TEST(TickBook, LookingUpTheNewestDayKeepsTodaysMonthInAFreeSlot) {
  FakeRecordIo io;
  TickLog log(io);
  TickBook book(log);
  const int64_t today = day(2026, 9, 21);
  book.ticked(kHabit, day(2026, 7, 5));  // an older month is shown
  book.newestDay(today);
  io.readAllCalls = 0;
  book.ticked(kHabit, today);
  book.ticked(kHabit, day(2026, 7, 5));
  EXPECT_EQ(io.readAllCalls, 0);
}

TEST(TickBook, AFailedReadIsReportedAndReadsAsNotTicked) {
  FakeRecordIo io;
  io.failReads = true;
  TickLog log(io);
  TickBook book(log);
  EXPECT_FALSE(book.ticked(kHabit, day(2026, 9, 20)));
  EXPECT_TRUE(book.readFailed());
}

TEST(TickLog, ATickFromANewerSchemaIsNeverRewritten) {
  FakeRecordIo io;
  const std::string id = records::makeId(kNow * 1000, 3);
  const std::string path = "/.flyleaf/ticks/2026-09.jsonl";
  const std::string live = "{\"id\":\"" + id + "\",\"t\":\"tick\",\"v\":2,\"c\":" + std::to_string(kNow) +
                           ",\"u\":" + std::to_string(kNow) + ",\"habit\":\"" + kHabit +
                           "\",\"day\":\"2026-09-20\",\"auto\":false,\"mood\":5}\n";
  io.files[path] = live;
  TickLog log(io);
  MonthTicks sep;
  ASSERT_TRUE(log.load(2026, 9, sep));
  ASSERT_TRUE(sep.ticked(kHabit, day(2026, 9, 20)));
  EXPECT_EQ(log.set(sep, kHabit, day(2026, 9, 20), false, false, kNow + 5, 5), TickLog::Result::NewerSchema);
  EXPECT_EQ(io.files[path], live);
  EXPECT_TRUE(sep.ticked(kHabit, day(2026, 9, 20)));
}
