#include <gtest/gtest.h>

#include <set>

#include "HabitStreak.h"

using namespace habits;

namespace {
struct Days {
  std::set<int64_t> set;
  TickedFn fn() {
    return [this](int64_t d) { return set.count(d) > 0; };
  }
  void add(int64_t from, int64_t to) {
    for (int64_t d = from; d <= to; ++d) set.insert(d);
  }
};
constexpr int64_t kToday = 20000;
}  // namespace

TEST(Streak, NoTicksIsZero) {
  Days d;
  EXPECT_EQ(currentStreak(d.fn(), kToday), 0u);
}

TEST(Streak, CountsDaysEndingToday) {
  Days d;
  d.add(kToday - 2, kToday);
  EXPECT_EQ(currentStreak(d.fn(), kToday), 3u);
}

TEST(Streak, StaysAliveWhileTodayIsPending) {
  Days d;
  d.add(kToday - 4, kToday - 1);
  EXPECT_EQ(currentStreak(d.fn(), kToday), 4u);
}

TEST(Streak, AMissedDayEndsIt) {
  Days d;
  d.add(kToday - 6, kToday - 3);  // then nothing yesterday or today
  EXPECT_EQ(currentStreak(d.fn(), kToday), 0u);
}

TEST(Streak, OnlyTheLatestRunCounts) {
  Days d;
  d.add(kToday - 20, kToday - 10);
  d.add(kToday - 1, kToday);
  EXPECT_EQ(currentStreak(d.fn(), kToday), 2u);
}

TEST(Streak, FillingAPastDayJoinsTwoRuns) {
  Days d;
  d.add(kToday - 5, kToday - 3);
  d.add(kToday - 1, kToday);
  EXPECT_EQ(currentStreak(d.fn(), kToday), 2u);
  d.set.insert(kToday - 2);  // edited from the calendar
  EXPECT_EQ(currentStreak(d.fn(), kToday), 6u);
  EXPECT_EQ(bestAfterTick(3, d.fn(), kToday - 2, kToday), 6u);
}

TEST(Streak, RunThroughSpansBothSides) {
  Days d;
  d.add(kToday - 5, kToday - 1);
  EXPECT_EQ(runThrough(d.fn(), kToday - 3, kToday), 5u);
  EXPECT_EQ(runThrough(d.fn(), kToday, kToday), 0u);
}

TEST(Streak, BestKeepsTheStoredValueWhenARunIsShorter) {
  Days d;
  d.add(kToday - 1, kToday);
  EXPECT_EQ(bestAfterTick(9, d.fn(), kToday, kToday), 9u);
}

TEST(Streak, RemovingFromARunShorterThanTheBestKeepsTheBest) {
  Days d;
  d.add(kToday - 30, kToday - 20);  // the best run, 11 Days
  d.add(kToday - 2, kToday);
  const uint32_t before = runThrough(d.fn(), kToday - 1, kToday);
  d.set.erase(kToday - 1);
  EXPECT_EQ(bestAfterRemoval(11, before, d.fn(), kToday - 40, kToday), 11u);
}

TEST(Streak, RemovingFromTheBestRunScansForTheNewBest) {
  Days d;
  d.add(kToday - 30, kToday - 20);  // 11 Days, the best
  d.add(kToday - 10, kToday - 6);   // 5 Days
  const uint32_t before = runThrough(d.fn(), kToday - 25, kToday);
  EXPECT_EQ(before, 11u);
  d.set.erase(kToday - 25);  // splits it into 5 and 5... left 5 (-30..-26), right 5 (-24..-20)
  EXPECT_EQ(bestAfterRemoval(11, before, d.fn(), kToday - 40, kToday), 5u);
}

TEST(Streak, RemovingTheOnlyTickGivesZero) {
  Days d;
  d.add(kToday, kToday);
  const uint32_t before = runThrough(d.fn(), kToday, kToday);
  d.set.clear();
  EXPECT_EQ(bestAfterRemoval(1, before, d.fn(), kToday - 3, kToday), 0u);
}
