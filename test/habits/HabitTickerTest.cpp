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
