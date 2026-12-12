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
    return setTick(list, book, id, ctx.today + dayOffset, on, automatic, ctx, 7);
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

// --- Linked Habits: the loop itself (the saved-Record wiring is in LinkedCheckTest) ---------------

TEST(TickLinkedHabits, TicksOnlyTheHabitsOfThatKindWhoseAmountIsReached) {
  Fixture f;
  const AmountFn enough = [](uint32_t& amount) {
    amount = 20;
    return true;
  };
  EXPECT_EQ(tickLinkedHabits(f.list, f.book, Link::Reading, f.ctx.today, enough, f.ctx, 1), 1u);
  EXPECT_TRUE(f.book.ticked(f.reading, f.ctx.today));
  EXPECT_FALSE(f.book.ticked(f.focus, f.ctx.today));
  EXPECT_FALSE(f.book.ticked(f.plain, f.ctx.today));
  EXPECT_EQ(tickLinkedHabits(f.list, f.book, Link::Focus, f.ctx.today, enough, f.ctx, 2), 1u);
  EXPECT_TRUE(f.book.ticked(f.focus, f.ctx.today));
}

TEST(TickLinkedHabits, AnAmountBelowTheTargetTicksNothing) {
  Fixture f;
  const AmountFn few = [](uint32_t& amount) {
    amount = 19;
    return true;
  };
  EXPECT_EQ(tickLinkedHabits(f.list, f.book, Link::Reading, f.ctx.today, few, f.ctx, 1), 0u);
  EXPECT_FALSE(f.book.ticked(f.reading, f.ctx.today));
}

TEST(TickLinkedHabits, AnUnreadableAmountChangesNothing) {
  Fixture f;
  const AmountFn bad = [](uint32_t&) { return false; };
  const auto files = f.io.files;
  EXPECT_EQ(tickLinkedHabits(f.list, f.book, Link::Reading, f.ctx.today, bad, f.ctx, 1), 0u);
  EXPECT_EQ(f.io.files, files);
}

TEST(TickLinkedHabits, WithoutAHabitOfThatKindTheAmountIsNotEvenRead) {
  FakeRecordIo io;
  HabitList list(io);
  list.load();
  list.add("Plain", Link::None, 0, kNoon, 1);
  TickLog log(io);
  TickBook book(log);
  int reads = 0;
  const AmountFn counting = [&reads](uint32_t& amount) {
    ++reads;
    amount = 99;
    return true;
  };
  EXPECT_EQ(tickLinkedHabits(list, book, Link::Reading, tasks::makeDayContext(kNoon, 0).today, counting,
                             tasks::makeDayContext(kNoon, 0), 1),
            0u);
  EXPECT_EQ(reads, 0);
}

TEST(TickLinkedHabits, NothingHappensWithoutAClock) {
  Fixture f;
  const AmountFn enough = [](uint32_t& amount) {
    amount = 99;
    return true;
  };
  const auto files = f.io.files;
  EXPECT_EQ(tickLinkedHabits(f.list, f.book, Link::Reading, 0, enough, tasks::makeDayContext(0, 0), 1), 0u);
  EXPECT_EQ(f.io.files, files);
}

TEST(HabitTicker, AnUnreadNewestDayRefusesTheEdit) {
  Fixture f;
  f.io.failReads = true;
  const auto files = f.io.files;
  EXPECT_EQ(setTick(f.list, f.book, f.plain, f.ctx.today, true, false, f.ctx, 7), TickResult::ReadFailed);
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

// ---- the Tick cache keeps the newest Tick Day itself ----

TEST(HabitTickerCache, SeveralTicksInARowReadTheCardOnlyForTheFirst) {
  Fixture f;
  EXPECT_EQ(f.tick(f.plain, -3, true), TickResult::Ok);
  f.io.readAllCalls = 0;
  EXPECT_EQ(f.tick(f.plain, -2, true), TickResult::Ok);
  EXPECT_EQ(f.tick(f.plain, -1, true), TickResult::Ok);
  EXPECT_EQ(f.tick(f.plain, 0, true), TickResult::Ok);
  EXPECT_EQ(f.io.readAllCalls, 0);
  EXPECT_EQ(f.streak(f.plain), 4u);
}

TEST(HabitTickerCache, ThePreparedNewestDayMakesTheFirstTickReadNothingMore) {
  Fixture f;
  ASSERT_TRUE(f.book.prepare(f.ctx.today));
  EXPECT_EQ(f.tick(f.plain, 0, true), TickResult::Ok);
  const int afterTick = f.io.readAllCalls;
  EXPECT_EQ(f.tick(f.plain, -1, true), TickResult::Ok);
  EXPECT_EQ(f.io.readAllCalls, afterTick);
}

TEST(HabitTickerCache, TheClockBehindATickJustMadeIsRefused) {
  Fixture f;
  ASSERT_EQ(f.tick(f.plain, 0, true), TickResult::Ok);
  const tasks::DayContext behind = tasks::makeDayContext(kNoon - kDayLen, 0);
  EXPECT_EQ(setTick(f.list, f.book, f.plain, behind.today, true, false, behind, 8), TickResult::ClockBehind);
  EXPECT_EQ(setTick(f.list, f.book, f.plain, behind.today - 1, true, false, behind, 8), TickResult::ClockBehind);
}

TEST(HabitTickerCache, AnUntickedDayDoesNotMoveTheNewestDay) {
  Fixture f;
  ASSERT_EQ(f.tick(f.plain, -1, true), TickResult::Ok);
  EXPECT_EQ(f.tick(f.plain, 0, false), TickResult::Ok);  // nothing to take back
  const tasks::DayContext yesterday = tasks::makeDayContext(kNoon - kDayLen, 0);
  EXPECT_EQ(setTick(f.list, f.book, f.plain, yesterday.today - 2, true, false, yesterday, 8), TickResult::Ok);
}

TEST(HabitTickerCache, ANewDayReadsTheNewestDayAgain) {
  Fixture f;
  ASSERT_EQ(f.tick(f.plain, 0, true), TickResult::Ok);
  f.io.readAllCalls = 0;
  const tasks::DayContext tomorrow = tasks::makeDayContext(kNoon + kDayLen, 0);
  EXPECT_EQ(setTick(f.list, f.book, f.plain, tomorrow.today, true, false, tomorrow, 8), TickResult::Ok);
  EXPECT_GT(f.io.readAllCalls, 0);
}

TEST(HabitTickerCache, ClearForgetsTheNewestDay) {
  Fixture f;
  ASSERT_EQ(f.tick(f.plain, 0, true), TickResult::Ok);
  TickBook other(f.log);  // another writer puts a Tick on a later Day (a clock that ran ahead)
  ASSERT_EQ(other.set(f.reading, f.ctx.today + 2, true, false, kNoon, 5), TickLog::Result::Ok);
  EXPECT_EQ(f.tick(f.plain, -1, true), TickResult::Ok);  // the cache has not heard of it
  f.book.clear();
  EXPECT_EQ(f.tick(f.plain, -2, true), TickResult::ClockBehind);
}

TEST(HabitTickerCache, SwapBringsTheNewestDayOfTheSpareBook) {
  Fixture f;
  TickBook spare(f.log);
  ASSERT_TRUE(spare.prepare(f.ctx.today));
  ASSERT_EQ(spare.set(f.plain, f.ctx.today + 2, true, false, kNoon, 5), TickLog::Result::Ok);
  f.book.swap(spare);
  f.io.readAllCalls = 0;
  EXPECT_EQ(f.tick(f.plain, 0, true), TickResult::ClockBehind);
  EXPECT_EQ(f.io.readAllCalls, 0);
}

TEST(HabitTickerCache, AnUnreadMonthRefusesTheTickAndIsReadAgainNextTime) {
  Fixture f;
  f.io.failReads = true;
  EXPECT_EQ(f.tick(f.plain, 0, true), TickResult::ReadFailed);
  f.io.failReads = false;
  EXPECT_EQ(f.tick(f.plain, 0, true), TickResult::Ok);
  EXPECT_TRUE(f.book.ticked(f.plain, f.ctx.today));
}

TEST(HabitTickerCache, TheMonthOnScreenSurvivesTicksOnAnOlderMonth) {
  Fixture f;
  const int64_t aug = tasks::dayOfCivil(2026, 8, 15);
  ASSERT_LT(aug, f.ctx.today - 30);
  EXPECT_FALSE(f.book.ticked(f.plain, aug));  // the calendar shows August
  EXPECT_EQ(setTick(f.list, f.book, f.plain, aug, true, false, f.ctx, 8), TickResult::Ok);
  f.io.readAllCalls = 0;
  EXPECT_EQ(setTick(f.list, f.book, f.plain, aug + 1, true, false, f.ctx, 9), TickResult::Ok);
  EXPECT_TRUE(f.book.ticked(f.plain, aug));
  EXPECT_EQ(f.io.readAllCalls, 0);
}

TEST(HabitTickerCache, FindingTheNewestDayDoesNotPushOutTheShownMonth) {
  Fixture f;
  const int64_t aug = tasks::dayOfCivil(2026, 8, 15);
  EXPECT_FALSE(f.book.ticked(f.plain, aug));  // August is shown; this month and the next are not cached
  EXPECT_TRUE(f.book.prepare(f.ctx.today));
  f.io.readAllCalls = 0;
  EXPECT_FALSE(f.book.ticked(f.plain, aug));
  EXPECT_EQ(f.io.readAllCalls, 0);
}
