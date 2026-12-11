#include <gtest/gtest.h>

#include <set>
#include <string_view>
#include <vector>

#include "HabitWeek.h"

namespace {

habits::TickedFn ticksOn(const std::set<int64_t>& days) {
  return [days](int64_t day) { return days.count(day) > 0; };
}

}  // namespace

TEST(HabitWeek, NoTicksIsAnEmptyStripAndNoStreak) {
  const habits::WeekStrip strip = habits::weekStrip(ticksOn({}), 100);
  for (bool on : strip.ticked) EXPECT_FALSE(on);
  EXPECT_EQ(0u, strip.streak);
}

TEST(HabitWeek, StripRunsOldestFirstEndingToday) {
  // Ticked: 6 days ago (the first dot), 4 days ago, and today (the last dot).
  const habits::WeekStrip strip = habits::weekStrip(ticksOn({94, 96, 100}), 100);
  const bool expected[7] = {true, false, true, false, false, false, true};
  for (int i = 0; i < 7; ++i) EXPECT_EQ(expected[i], strip.ticked[i]) << "dot " << i;
}

TEST(HabitWeek, DaysOlderThanSevenAreNotShown) {
  const habits::WeekStrip strip = habits::weekStrip(ticksOn({93}), 100);
  for (bool on : strip.ticked) EXPECT_FALSE(on);
}

TEST(HabitWeek, StreakCountsConsecutiveDaysEndingToday) {
  const habits::WeekStrip strip = habits::weekStrip(ticksOn({98, 99, 100}), 100);
  EXPECT_EQ(3u, strip.streak);
}

TEST(HabitWeek, StreakStaysAliveWhileTodayIsPending) {
  const habits::WeekStrip strip = habits::weekStrip(ticksOn({98, 99}), 100);
  EXPECT_FALSE(strip.ticked[6]);
  EXPECT_EQ(2u, strip.streak);
}

TEST(HabitWeek, StreakReachesBeyondTheSevenDotsOfTheStrip) {
  std::set<int64_t> days;
  for (int64_t d = 80; d <= 100; ++d) days.insert(d);
  EXPECT_EQ(21u, habits::weekStrip(ticksOn(days), 100).streak);
}

TEST(HabitWeek, LeftTodayListsTheUntickedTitlesInOrder) {
  const std::vector<std::string_view> titles = {"Read", "Run", "Stretch"};
  const bool ticked[3] = {false, true, false};
  char out[64];
  habits::leftToday(titles, ticked, out);
  EXPECT_STREQ("Read, Stretch", out);
}

TEST(HabitWeek, LeftTodayIsEmptyWhenAllAreTicked) {
  const std::vector<std::string_view> titles = {"Read", "Run"};
  const bool ticked[2] = {true, true};
  char out[64];
  habits::leftToday(titles, ticked, out);
  EXPECT_STREQ("", out);
}

TEST(HabitWeek, LeftTodayIsEmptyWithoutHabits) {
  char out[8] = "x";
  habits::leftToday({}, {}, out);
  EXPECT_STREQ("", out);
}

TEST(HabitWeek, LeftTodayIsCutWithAnEllipsisAtACharacterBoundary) {
  // "Read, Caf\xC3\xA9 time" in 13 bytes: 10 fit before the 3-byte ellipsis, but the 10th would split "\xC3\xA9".
  const std::vector<std::string_view> titles = {"Read", "Caf\xC3\xA9 time"};
  const bool ticked[2] = {false, false};
  char out[14];
  habits::leftToday(titles, ticked, out);
  EXPECT_STREQ("Read, Caf\xE2\x80\xA6", out);
  char roomy[64];
  habits::leftToday(titles, ticked, roomy);
  EXPECT_STREQ("Read, Caf\xC3\xA9 time", roomy);
}
