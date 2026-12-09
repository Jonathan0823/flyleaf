#include <gtest/gtest.h>

#include "FakeRecordIo.h"
#include "HabitTicker.h"

using namespace habits;

namespace {
constexpr int64_t kNoon = 1'790'000'000 - 1'790'000'000 % 86400 + 43200;  // a UTC midday, offset 0
constexpr int64_t kDayLen = 86400;

struct Fixture {
  FakeRecordIo io;
  HabitList list{io};
  TickLog log{io};
  TickBook book{log};
  tasks::DayContext ctx = tasks::makeDayContext(kNoon, 0);
  std::string plain, reading, focus, expense;
  Fixture() {
    list.load();
    // Created 40 Days ago so past Days can be edited.
    list.add("Plain", Link::None, 0, kNoon - 40 * kDayLen, 1, &plain);
    list.add("Read", Link::Reading, 20, kNoon - 40 * kDayLen, 2, &reading);
    list.add("Focus", Link::Focus, 2, kNoon - 40 * kDayLen, 3, &focus);
    list.add("Spend", Link::Expense, 1, kNoon - 40 * kDayLen, 4, &expense);
  }
  TickResult tick(const std::string& id, int64_t dayOffset, bool on, bool automatic = false) {
    return setTick(list, book, id, ctx.today + dayOffset, on, automatic, ctx, book.newestDay(ctx.today), 7);
  }
  uint32_t streak(const std::string& id) {
    return currentStreak([&](int64_t d) { return book.ticked(id, d); }, ctx.today);
  }
  uint32_t best(const std::string& id) { return list.find(id)->best; }
};
}  // namespace

TEST(HabitTicker, TickingTodayStartsAStreakAndTheBest) {
  Fixture f;
  EXPECT_EQ(f.tick(f.plain, 0, true), TickResult::Ok);
  EXPECT_EQ(f.streak(f.plain), 1u);
  EXPECT_EQ(f.best(f.plain), 1u);
}

TEST(HabitTicker, TicksOfAnotherHabitDontCount) {
  Fixture f;
  f.tick(f.plain, 0, true);
  EXPECT_EQ(f.streak(f.reading), 0u);
}

TEST(HabitTicker, PendingTodayKeepsTheStreakAlive) {
  Fixture f;
  f.tick(f.plain, -3, true);
  f.tick(f.plain, -2, true);
  f.tick(f.plain, -1, true);
  EXPECT_EQ(f.streak(f.plain), 3u);
  EXPECT_EQ(f.best(f.plain), 3u);
}

TEST(HabitTicker, AMissedDayEndsTheStreakButKeepsTheBest) {
  Fixture f;
  f.tick(f.plain, -5, true);
  f.tick(f.plain, -4, true);
  f.tick(f.plain, -3, true);
  EXPECT_EQ(f.streak(f.plain), 0u);
  EXPECT_EQ(f.best(f.plain), 3u);
}

TEST(HabitTicker, EditingAPastDayJoinsRuns) {
  Fixture f;
  f.tick(f.plain, -5, true);
  f.tick(f.plain, -4, true);
  f.tick(f.plain, -2, true);
  f.tick(f.plain, -1, true);
  f.tick(f.plain, 0, true);
  EXPECT_EQ(f.streak(f.plain), 3u);
  EXPECT_EQ(f.best(f.plain), 3u);
  f.tick(f.plain, -3, true);  // the gap, filled from the calendar
  EXPECT_EQ(f.streak(f.plain), 6u);
  EXPECT_EQ(f.best(f.plain), 6u);
}

TEST(HabitTicker, RemovingATickFromTheBestRunLowersTheBest) {
  Fixture f;
  for (int d = -10; d <= -6; ++d) f.tick(f.plain, d, true);  // 5 Days
  for (int d = -3; d <= -2; ++d) f.tick(f.plain, d, true);   // 2 Days
  EXPECT_EQ(f.best(f.plain), 5u);
  EXPECT_EQ(f.tick(f.plain, -8, false), TickResult::Ok);  // splits the 5 into 2 and 2
  EXPECT_EQ(f.best(f.plain), 2u);
}

TEST(HabitTicker, RemovingATickFromAShorterRunKeepsTheBest) {
  Fixture f;
  for (int d = -10; d <= -6; ++d) f.tick(f.plain, d, true);
  f.tick(f.plain, -2, true);
  f.tick(f.plain, -1, true);
  f.tick(f.plain, -1, false);
  EXPECT_EQ(f.best(f.plain), 5u);
}

TEST(HabitTicker, TheBestSurvivesARestart) {
  Fixture f;
  for (int d = -3; d <= -1; ++d) f.tick(f.plain, d, true);
  HabitList list2(f.io);
  ASSERT_TRUE(list2.load());
  EXPECT_EQ(list2.find(f.plain)->best, 3u);
}

TEST(HabitTicker, TickingTwiceWritesNothingMore) {
  Fixture f;
  f.tick(f.plain, 0, true);
  const auto files = f.io.files;
  EXPECT_EQ(f.tick(f.plain, 0, true), TickResult::Ok);
  EXPECT_EQ(f.io.files, files);
}

TEST(HabitTicker, DateSafety) {
  Fixture f;
  EXPECT_EQ(f.tick(f.plain, 1, true), TickResult::Future);
  EXPECT_EQ(f.tick(f.plain, -41, true), TickResult::BeforeStart);
  const auto files = f.io.files;
  f.ctx = tasks::makeDayContext(0, 0);  // the clock is unset
  EXPECT_EQ(f.tick(f.plain, 0, true), TickResult::ClockUnset);
  EXPECT_EQ(f.io.files, files);
}

TEST(HabitTicker, AClockBehindTheNewestTickAsksForTheDate) {
  Fixture f;
  f.tick(f.plain, 0, true);
  // The clock jumps back two Days; the Tick of "today" now lies in the future.
  f.ctx = tasks::makeDayContext(kNoon - 2 * kDayLen, 0);
  const auto files = f.io.files;
  EXPECT_EQ(f.tick(f.plain, 0, true), TickResult::ClockBehind);
  EXPECT_EQ(f.io.files, files);
}

TEST(HabitTicker, UnknownHabit) {
  Fixture f;
  EXPECT_EQ(f.tick("0000000000000000", 0, true), TickResult::NotFound);
}

// --- Linked Habits -----------------------------------------------------------------------

namespace {
struct Totals {
  uint32_t minutes = 0;
  uint32_t focus = 0;
  int64_t askedDay = 0;
  int calls = 0;
  DayTotals provider() {
    DayTotals t;
    t.readMinutes = [this](int64_t day, uint32_t& m) {
      askedDay = day;
      ++calls;
      m = minutes;
      return true;
    };
    t.focusCompleted = [this](int64_t day, uint32_t& n) {
      askedDay = day;
      ++calls;
      n = focus;
      return true;
    };
    return t;
  }
};
}  // namespace

TEST(LinkedHabits, ReadingTicksOnceTheMinutesAreReached) {
  Fixture f;
  Totals t;
  t.minutes = 19;
  EXPECT_EQ(applyLinkedHabits(f.list, f.book, Link::Reading, kNoon - 600, f.ctx, t.provider(), 1), 0u);
  EXPECT_FALSE(f.book.ticked(f.reading, f.ctx.today));
  t.minutes = 20;
  EXPECT_EQ(applyLinkedHabits(f.list, f.book, Link::Reading, kNoon - 600, f.ctx, t.provider(), 1), 1u);
  EXPECT_TRUE(f.book.ticked(f.reading, f.ctx.today));
  EXPECT_EQ(f.streak(f.reading), 1u);
}

TEST(LinkedHabits, ASecondCheckNeverDuplicatesTheTick) {
  Fixture f;
  Totals t;
  t.minutes = 60;
  applyLinkedHabits(f.list, f.book, Link::Reading, kNoon, f.ctx, t.provider(), 1);
  const auto files = f.io.files;
  EXPECT_EQ(applyLinkedHabits(f.list, f.book, Link::Reading, kNoon, f.ctx, t.provider(), 2), 0u);
  EXPECT_EQ(f.io.files, files);
  // After a restart too.
  TickLog log2(f.io);
  TickBook book2(log2);
  HabitList list2(f.io);
  ASSERT_TRUE(list2.load());
  EXPECT_EQ(applyLinkedHabits(list2, book2, Link::Reading, kNoon, f.ctx, t.provider(), 3), 0u);
  EXPECT_EQ(f.io.files, files);
}

TEST(LinkedHabits, FocusUsesCompletedSessionsOnly) {
  Fixture f;
  Totals t;
  t.minutes = 500;
  t.focus = 1;
  EXPECT_EQ(applyLinkedHabits(f.list, f.book, Link::Focus, kNoon, f.ctx, t.provider(), 1), 0u);
  t.focus = 2;
  EXPECT_EQ(applyLinkedHabits(f.list, f.book, Link::Focus, kNoon, f.ctx, t.provider(), 1), 1u);
  EXPECT_TRUE(f.book.ticked(f.focus, f.ctx.today));
  EXPECT_FALSE(f.book.ticked(f.reading, f.ctx.today));  // a Reading Habit isn't touched by a Focus Session
}

TEST(LinkedHabits, AReadingSessionLeavesPlainAndFocusHabitsAlone) {
  Fixture f;
  Totals t;
  t.minutes = 999;
  t.focus = 99;
  applyLinkedHabits(f.list, f.book, Link::Reading, kNoon, f.ctx, t.provider(), 1);
  EXPECT_FALSE(f.book.ticked(f.plain, f.ctx.today));
  EXPECT_FALSE(f.book.ticked(f.focus, f.ctx.today));
}

TEST(LinkedHabits, UndoHoldsForTheRestOfTheDay) {
  Fixture f;
  Totals t;
  t.minutes = 30;
  applyLinkedHabits(f.list, f.book, Link::Reading, kNoon, f.ctx, t.provider(), 1);
  ASSERT_EQ(f.tick(f.reading, 0, false), TickResult::Ok);  // the owner takes the automatic Tick back
  t.minutes = 90;                                          // more reading the same Day
  EXPECT_EQ(applyLinkedHabits(f.list, f.book, Link::Reading, kNoon + 3600, f.ctx, t.provider(), 2), 0u);
  EXPECT_FALSE(f.book.ticked(f.reading, f.ctx.today));
  // ...also after a restart.
  TickLog log2(f.io);
  TickBook book2(log2);
  HabitList list2(f.io);
  ASSERT_TRUE(list2.load());
  EXPECT_EQ(applyLinkedHabits(list2, book2, Link::Reading, kNoon + 7200, f.ctx, t.provider(), 3), 0u);
}

TEST(ExpenseLinkedHabit, TheFirstExpenseOfADayTicksIt) {
  Fixture f;
  EXPECT_EQ(applyExpenseLinkedHabits(f.list, f.book, f.ctx.today, f.ctx, 1), 1u);
  EXPECT_TRUE(f.book.ticked(f.expense, f.ctx.today));
  EXPECT_EQ(f.streak(f.expense), 1u);
  // Only the Expense Linked Habit is touched.
  EXPECT_FALSE(f.book.ticked(f.plain, f.ctx.today));
  EXPECT_FALSE(f.book.ticked(f.reading, f.ctx.today));
  EXPECT_FALSE(f.book.ticked(f.focus, f.ctx.today));
}

TEST(ExpenseLinkedHabit, AnotherExpenseNeverDuplicatesTheTick) {
  Fixture f;
  applyExpenseLinkedHabits(f.list, f.book, f.ctx.today, f.ctx, 1);
  const auto files = f.io.files;
  EXPECT_EQ(applyExpenseLinkedHabits(f.list, f.book, f.ctx.today, f.ctx, 2), 0u);
  EXPECT_EQ(f.io.files, files);
}

TEST(ExpenseLinkedHabit, UndoHoldsForTheRestOfTheDay) {
  Fixture f;
  applyExpenseLinkedHabits(f.list, f.book, f.ctx.today, f.ctx, 1);
  ASSERT_EQ(f.tick(f.expense, 0, false), TickResult::Ok);  // the owner takes the automatic Tick back
  EXPECT_EQ(applyExpenseLinkedHabits(f.list, f.book, f.ctx.today, f.ctx, 2), 0u);
  EXPECT_FALSE(f.book.ticked(f.expense, f.ctx.today));
  // ...also after a restart.
  TickLog log2(f.io);
  TickBook book2(log2);
  HabitList list2(f.io);
  ASSERT_TRUE(list2.load());
  EXPECT_EQ(applyExpenseLinkedHabits(list2, book2, f.ctx.today, f.ctx, 3), 0u);
}

TEST(ExpenseLinkedHabit, UndoHoldsOnAPastDayAnExpenseIsMovedOnto) {
  Fixture f;
  applyExpenseLinkedHabits(f.list, f.book, f.ctx.today - 3, f.ctx, 1);
  ASSERT_EQ(f.tick(f.expense, -3, false), TickResult::Ok);  // the owner takes the automatic Tick back
  EXPECT_EQ(applyExpenseLinkedHabits(f.list, f.book, f.ctx.today - 3, f.ctx, 2), 0u);
  EXPECT_FALSE(f.book.ticked(f.expense, f.ctx.today - 3));
}

TEST(ExpenseLinkedHabit, AnExpenseMovedOntoAPastDayTicksThatDay) {
  Fixture f;
  EXPECT_EQ(applyExpenseLinkedHabits(f.list, f.book, f.ctx.today - 3, f.ctx, 1), 1u);
  EXPECT_TRUE(f.book.ticked(f.expense, f.ctx.today - 3));
  EXPECT_FALSE(f.book.ticked(f.expense, f.ctx.today));
}

TEST(ExpenseLinkedHabit, ADayBeforeTheHabitExistedOrInTheFutureIsLeftAlone) {
  Fixture f;
  EXPECT_EQ(applyExpenseLinkedHabits(f.list, f.book, f.ctx.today - 100, f.ctx, 1), 0u);
  EXPECT_EQ(applyExpenseLinkedHabits(f.list, f.book, f.ctx.today + 1, f.ctx, 1), 0u);
}

TEST(ExpenseLinkedHabit, NothingHappensWithoutAClock) {
  Fixture f;
  const auto files = f.io.files;
  EXPECT_EQ(applyExpenseLinkedHabits(f.list, f.book, 0, tasks::makeDayContext(0, 0), 1), 0u);
  EXPECT_EQ(f.io.files, files);
}

TEST(ExpenseLinkedHabit, SessionChecksLeaveItAlone) {
  Fixture f;
  Totals t;
  t.minutes = 999;
  t.focus = 99;
  applyLinkedHabits(f.list, f.book, Link::Reading, kNoon, f.ctx, t.provider(), 1);
  applyLinkedHabits(f.list, f.book, Link::Focus, kNoon, f.ctx, t.provider(), 2);
  EXPECT_EQ(applyLinkedHabits(f.list, f.book, Link::Expense, kNoon, f.ctx, t.provider(), 3), 0u);
  EXPECT_FALSE(f.book.ticked(f.expense, f.ctx.today));
}

TEST(LinkedHabits, TheHoldEndsAtMidnight) {
  Fixture f;
  Totals t;
  t.minutes = 30;
  applyLinkedHabits(f.list, f.book, Link::Reading, kNoon, f.ctx, t.provider(), 1);
  f.tick(f.reading, 0, false);
  // The next Day: a fresh Day with its own total.
  f.ctx = tasks::makeDayContext(kNoon + kDayLen, 0);
  EXPECT_EQ(applyLinkedHabits(f.list, f.book, Link::Reading, kNoon + kDayLen, f.ctx, t.provider(), 2), 1u);
  EXPECT_TRUE(f.book.ticked(f.reading, f.ctx.today));
  EXPECT_FALSE(f.book.ticked(f.reading, f.ctx.today - 1));
}

TEST(LinkedHabits, ASessionOverMidnightCountsForTheDayItStarted) {
  Fixture f;
  Totals t;
  t.minutes = 25;
  const int64_t midnight = kNoon + 43200;            // next UTC midnight
  f.ctx = tasks::makeDayContext(midnight + 600, 0);  // saved at 00:10
  const int64_t started = midnight - 1200;           // 23:40 the Day before
  EXPECT_EQ(applyLinkedHabits(f.list, f.book, Link::Reading, started, f.ctx, t.provider(), 1), 1u);
  EXPECT_EQ(t.askedDay, f.ctx.today - 1);
  EXPECT_TRUE(f.book.ticked(f.reading, f.ctx.today - 1));
  EXPECT_FALSE(f.book.ticked(f.reading, f.ctx.today));
}

TEST(LinkedHabits, NothingHappensWithoutAClockOrALinkedHabit) {
  Fixture f;
  Totals t;
  t.minutes = 99;
  const auto unset = tasks::makeDayContext(0, 0);
  EXPECT_EQ(applyLinkedHabits(f.list, f.book, Link::Reading, 0, unset, t.provider(), 1), 0u);
  EXPECT_TRUE(f.io.files.count("/.flyleaf/ticks/") == 0);

  FakeRecordIo io2;
  HabitList list2(io2);
  list2.load();
  list2.add("Plain", Link::None, 0, kNoon, 1);
  TickLog log2(io2);
  TickBook book2(log2);
  Totals t2;
  EXPECT_EQ(applyLinkedHabits(list2, book2, Link::Reading, kNoon, f.ctx, t2.provider(), 1), 0u);
  EXPECT_EQ(t2.calls, 0);  // no Linked Habit: the totals aren't even read
}

TEST(LinkedHabits, AnUnreadableTotalChangesNothing) {
  Fixture f;
  DayTotals bad;
  bad.readMinutes = [](int64_t, uint32_t&) { return false; };
  const auto files = f.io.files;
  EXPECT_EQ(applyLinkedHabits(f.list, f.book, Link::Reading, kNoon, f.ctx, bad, 1), 0u);
  EXPECT_EQ(f.io.files, files);
}

TEST(HabitTicker, AnUnreadNewestDayRefusesTheEdit) {
  Fixture f;
  const auto files = f.io.files;
  EXPECT_EQ(setTick(f.list, f.book, f.plain, f.ctx.today, true, false, f.ctx, kNewestUnknown, 7),
            TickResult::ReadFailed);
  EXPECT_EQ(f.io.files, files);
}

TEST(HabitTicker, TheBestIsRescannedFromBeforeAHabitCreatedWithoutAClock) {
  Fixture f;
  std::string late;
  ASSERT_EQ(f.list.add("Late", Link::None, 0, 0, 9, &late), HabitList::Result::Ok);  // created: clock unset
  ASSERT_EQ(f.book.set(late, f.ctx.today - 1, true, false, kNoon, 5), TickLog::Result::Ok);
  EXPECT_EQ(f.tick(late, 0, true), TickResult::Ok);
  EXPECT_EQ(f.best(late), 2u);
  EXPECT_EQ(f.tick(late, 0, false), TickResult::Ok);
  EXPECT_EQ(f.best(late), 1u);
}
