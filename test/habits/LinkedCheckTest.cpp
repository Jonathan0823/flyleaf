#include <gtest/gtest.h>

#include "FakeRecordIo.h"
#include "HabitTicker.h"
#include "LinkedCheck.h"
#include "ZoneGuard.h"
#include "day/Day.h"
#include "focus/FocusLog.h"
#include "reading/ReadingLog.h"
#include "records/RecordId.h"

using namespace habits;
using habitlinker::Saved;

namespace {
constexpr int64_t kMidnight = 1'789'948'800;  // 2026-09-21 00:00 UTC
constexpr int64_t kNoon = kMidnight + 43200;
constexpr int64_t kDayLen = 86400;

// Saved Records go in through the in-memory Record files; Ticks are read back from them with a fresh TickBook.
struct Fixture {
  FakeRecordIo io;
  tasks::DayContext ctx = tasks::makeDayContext(kNoon, 0);
  std::string plain, reading, focus, expense;
  uint32_t seq = 0;

  Fixture() {
    habitlinker::forgetShortcut();
    HabitList list(io);
    list.load();
    // Created 40 Days ago so past Days can be ticked.
    list.add("Plain", Link::None, 0, kNoon - 40 * kDayLen, 1, &plain);
    list.add("Read", Link::Reading, 20, kNoon - 40 * kDayLen, 2, &reading);
    list.add("Focus", Link::Focus, 2, kNoon - 40 * kDayLen, 3, &focus);
    list.add("Spend", Link::Expense, 1, kNoon - 40 * kDayLen, 4, &expense);
  }

  // A Reading Session saved on the card; returns its start.
  int64_t read(int64_t start, uint32_t seconds) {
    reading::SessionRecord s;
    s.id = records::makeId(start * 1000, ++seq);
    s.book = "/a.epub";
    s.start = start;
    s.end = start + seconds;
    s.seconds = seconds;
    s.pages = 5;
    EXPECT_EQ(reading::ReadingLog(io).append(s, s.end), reading::ReadingLog::Result::Ok);
    return start;
  }
  // A Focus Session whose timer ran out, saved on the card; returns its start.
  int64_t focusDone(int64_t start) {
    focuslog::FocusLog log(io);
    EXPECT_EQ(log.begin(start, ++seq, 1500, "", ""), focuslog::FocusLog::Result::Ok);
    EXPECT_EQ(log.end(start + 1500, start + 1500, true), focuslog::FocusLog::Result::Ok);
    EXPECT_EQ(log.answer(start + 1500, focuslog::Outcome::Done), focuslog::FocusLog::Result::Ok);
    return start;
  }
  size_t check(const Saved& saved, uint32_t random = 7) { return habitlinker::check(io, ctx, saved, random).ticked; }
  bool ticked(const std::string& id, int64_t day) {
    TickLog log(io);
    TickBook book(log);
    return book.ticked(id, day);
  }
  // The owner takes an automatic Tick back.
  void untick(const std::string& id, int64_t day) {
    HabitList list(io);
    ASSERT_TRUE(list.load());
    TickLog log(io);
    TickBook book(log);
    ASSERT_EQ(setTick(list, book, id, day, false, false, ctx, book.newestDay(ctx.today), 9), TickResult::Ok);
  }
};
}  // namespace

TEST(LinkedCheck, ReadingTicksOnceTheMinutesAreReached) {
  Fixture f;
  f.read(kNoon - 3600, 19 * 60);
  EXPECT_EQ(f.check(Saved::readingSession(kNoon - 3600)), 0u);
  EXPECT_FALSE(f.ticked(f.reading, f.ctx.today));
  f.read(kNoon - 1800, 60);  // 20 minutes in all
  EXPECT_EQ(f.check(Saved::readingSession(kNoon - 1800)), 1u);
  EXPECT_TRUE(f.ticked(f.reading, f.ctx.today));
  EXPECT_FALSE(f.ticked(f.plain, f.ctx.today));
  EXPECT_FALSE(f.ticked(f.focus, f.ctx.today));
  EXPECT_FALSE(f.ticked(f.expense, f.ctx.today));
}

TEST(LinkedCheck, ASecondCheckNeverDuplicatesTheTick) {
  Fixture f;
  f.read(kNoon - 3600, 3600);
  ASSERT_EQ(f.check(Saved::readingSession(kNoon - 3600)), 1u);
  const auto files = f.io.files;
  EXPECT_EQ(f.check(Saved::readingSession(kNoon - 3600)), 0u);
  EXPECT_EQ(f.io.files, files);
}

TEST(LinkedCheck, FocusCountsCompletedSessionsOnly) {
  Fixture f;
  f.read(kNoon - 7200, 7200);  // plenty of reading: it must not tick the Focus Habit
  f.focusDone(kNoon - 3600);
  EXPECT_EQ(f.check(Saved::focusSession(kNoon - 3600)), 0u);
  f.focusDone(kNoon - 1800);
  EXPECT_EQ(f.check(Saved::focusSession(kNoon - 1800)), 1u);
  EXPECT_TRUE(f.ticked(f.focus, f.ctx.today));
  EXPECT_FALSE(f.ticked(f.reading, f.ctx.today));  // a Focus Session leaves the Reading Habit alone
}

TEST(LinkedCheck, ASessionOverMidnightCountsForTheDayItStarted) {
  Fixture f;
  const int64_t started = f.read(kMidnight + kDayLen - 1200, 25 * 60);  // 23:40 to 00:05
  f.ctx = tasks::makeDayContext(kMidnight + kDayLen + 600, 0);          // saved at 00:10
  EXPECT_EQ(f.check(Saved::readingSession(started)), 1u);
  EXPECT_TRUE(f.ticked(f.reading, f.ctx.today - 1));
  EXPECT_FALSE(f.ticked(f.reading, f.ctx.today));
}

TEST(LinkedCheck, ADayIsLocalMidnightToLocalMidnight) {
  ZoneGuard zone("WIB-7");
  Fixture f;
  // 23:40 on 2026-09-21 in Jakarta is 16:40 UTC, still the 21st there.
  const int64_t started = f.read(kMidnight + 16 * 3600 + 40 * 60, 25 * 60);
  f.ctx = localday::contextAt(started + 25 * 60 + 600);  // saved at 00:15 local on the 22nd
  ASSERT_EQ(f.ctx.today, localday::dayOf(started) + 1);
  EXPECT_EQ(f.check(Saved::readingSession(started)), 1u);
  EXPECT_TRUE(f.ticked(f.reading, f.ctx.today - 1));
  EXPECT_FALSE(f.ticked(f.reading, f.ctx.today));
}

TEST(LinkedCheck, AnUndoneTickStaysUndoneThatDay) {
  Fixture f;
  f.read(kNoon - 3600, 30 * 60);
  ASSERT_EQ(f.check(Saved::readingSession(kNoon - 3600)), 1u);
  f.untick(f.reading, f.ctx.today);
  f.read(kNoon - 1800, 3600);  // more reading the same Day
  EXPECT_EQ(f.check(Saved::readingSession(kNoon - 1800)), 0u);
  EXPECT_FALSE(f.ticked(f.reading, f.ctx.today));
}

TEST(LinkedCheck, TheFirstExpenseOfADayTicksOnlyTheExpenseHabit) {
  Fixture f;
  EXPECT_EQ(f.check(Saved::expense(f.ctx.today)), 1u);
  EXPECT_TRUE(f.ticked(f.expense, f.ctx.today));
  EXPECT_FALSE(f.ticked(f.plain, f.ctx.today));
  EXPECT_FALSE(f.ticked(f.reading, f.ctx.today));
  EXPECT_FALSE(f.ticked(f.focus, f.ctx.today));
  const auto files = f.io.files;
  EXPECT_EQ(f.check(Saved::expense(f.ctx.today)), 0u);  // another Expense the same Day
  EXPECT_EQ(f.io.files, files);
}

TEST(LinkedCheck, AnExpenseMovedToAnotherDayChecksThatDay) {
  Fixture f;
  EXPECT_EQ(f.check(Saved::expense(f.ctx.today - 3, f.ctx.today)), 1u);
  EXPECT_TRUE(f.ticked(f.expense, f.ctx.today - 3));
  EXPECT_FALSE(f.ticked(f.expense, f.ctx.today));
}

TEST(LinkedCheck, ChoosingTheDayAnExpenseAlreadyHasTicksNothing) {
  Fixture f;
  const auto files = f.io.files;
  EXPECT_EQ(f.check(Saved::expense(f.ctx.today - 2, f.ctx.today - 2)), 0u);
  EXPECT_FALSE(f.ticked(f.expense, f.ctx.today - 2));
  EXPECT_EQ(f.io.files, files);
}

TEST(LinkedCheck, AnUndoneExpenseTickStaysUndoneOnAMovedToDay) {
  Fixture f;
  ASSERT_EQ(f.check(Saved::expense(f.ctx.today - 3)), 1u);
  f.untick(f.expense, f.ctx.today - 3);
  EXPECT_EQ(f.check(Saved::expense(f.ctx.today - 3, f.ctx.today)), 0u);
  EXPECT_FALSE(f.ticked(f.expense, f.ctx.today - 3));
}

TEST(LinkedCheck, ADayBeforeTheHabitExistedOrInTheFutureIsLeftAlone) {
  Fixture f;
  EXPECT_EQ(f.check(Saved::expense(f.ctx.today - 100)), 0u);
  EXPECT_EQ(f.check(Saved::expense(f.ctx.today + 1)), 0u);
}

TEST(LinkedCheck, WithoutAClockNothingIsTickedAndASessionAsksForIt) {
  Fixture f;
  f.read(kNoon - 3600, 3600);
  const auto files = f.io.files;
  f.ctx = tasks::makeDayContext(0, 0);
  const auto session = habitlinker::check(f.io, f.ctx, Saved::readingSession(kNoon - 3600), 1);
  EXPECT_EQ(session.ticked, 0u);
  EXPECT_TRUE(session.clockMissing);
  const auto spent = habitlinker::check(f.io, f.ctx, Saved::expense(kNoon / kDayLen), 1);
  EXPECT_EQ(spent.ticked, 0u);
  EXPECT_FALSE(spent.clockMissing);
  EXPECT_EQ(f.io.files, files);
}

TEST(LinkedCheck, AFailedReadChangesNothingAndTheNextSaveStillTicks) {
  Fixture f;
  f.read(kNoon - 3600, 3600);
  const auto files = f.io.files;
  f.io.failReads = true;
  EXPECT_EQ(f.check(Saved::readingSession(kNoon - 3600)), 0u);
  EXPECT_EQ(f.io.files, files);
  f.io.failReads = false;
  EXPECT_EQ(f.check(Saved::readingSession(kNoon - 3600)), 1u);
  EXPECT_TRUE(f.ticked(f.reading, f.ctx.today));
}

TEST(LinkedCheck, WithNoLinkedHabitASaveReadsNothingFromTheCard) {
  FakeRecordIo io;
  habitlinker::forgetShortcut();
  HabitList list(io);
  ASSERT_TRUE(list.load());
  ASSERT_EQ(list.add("Plain", Link::None, 0, kNoon, 1), HabitList::Result::Ok);
  ASSERT_TRUE(habitlinker::knownNoLinked());
  const tasks::DayContext ctx = tasks::makeDayContext(kNoon, 0);
  io.failReads = true;  // a read would fail the load, and a failed load forgets the shortcut
  EXPECT_EQ(habitlinker::check(io, ctx, Saved::readingSession(kNoon - 600), 1).ticked, 0u);
  EXPECT_EQ(habitlinker::check(io, ctx, Saved::focusSession(kNoon - 600), 1).ticked, 0u);
  EXPECT_EQ(habitlinker::check(io, ctx, Saved::expense(ctx.today), 1).ticked, 0u);
  EXPECT_TRUE(habitlinker::knownNoLinked());
}

TEST(LinkedCheck, TheShortcutFollowsHabitListLoadsChangesAndFailedLoads) {
  FakeRecordIo io;
  habitlinker::forgetShortcut();
  HabitList list(io);
  EXPECT_FALSE(habitlinker::knownNoLinked());  // never loaded: unknown
  ASSERT_TRUE(list.load());
  EXPECT_TRUE(habitlinker::knownNoLinked());  // an empty file has nothing linked
  std::string linked;
  ASSERT_EQ(list.add("Read", Link::Reading, 10, kNoon, 2, &linked), HabitList::Result::Ok);
  EXPECT_FALSE(habitlinker::knownNoLinked());
  HabitEdit unlink;
  unlink.setLink = true;
  ASSERT_EQ(list.update(linked, unlink, kNoon + 1), HabitList::Result::Ok);
  EXPECT_TRUE(habitlinker::knownNoLinked());
  io.failReads = true;
  HabitList again(io);
  EXPECT_FALSE(again.load());
  EXPECT_FALSE(habitlinker::knownNoLinked());  // a failed load: unknown, so the next save reads the card
}
