#include <gtest/gtest.h>

#include "PlannerStats.h"

using namespace tasks;

namespace {

constexpr int64_t kNow = 1'790'000'000;  // some instant in 2026 (UTC)
constexpr int64_t kToday = kNow / 86400;

Task make(const char* id, int64_t due = -1, bool pinned = false, bool done = false, int64_t doneAt = 0) {
  Task t;
  t.id = id;
  t.title = id;
  t.created = 1;
  if (due >= 0) {
    t.hasDue = true;
    t.due = due;
  }
  t.pinned = pinned;
  t.done = done;
  t.doneAt = doneAt;
  return t;
}

}  // namespace

TEST(PlannerStats, EmptyListIsAllZero) {
  const TaskVec tasks;
  const PlannerCounts c = plannerCounts(tasks, makeDayContext(kNow, 0));
  EXPECT_EQ(0u, c.done);
  EXPECT_EQ(0u, c.total);
  EXPECT_EQ(0u, c.overdue);
  EXPECT_EQ(0, c.oldestOverdueDays);
}

TEST(PlannerStats, TotalIsTodayListPlusDoneToday) {
  TaskVec tasks;
  tasks.push_back(make("late", kToday - 3));
  tasks.push_back(make("due", kToday));
  tasks.push_back(make("pin", -1, true));
  tasks.push_back(make("later", kToday + 5));  // not on Today
  tasks.push_back(make("finished", kToday, false, true, kNow - 60));
  tasks.push_back(make("old done", kToday - 4, false, true, kNow - 3 * 86400));  // done on an earlier Day
  const PlannerCounts c = plannerCounts(tasks, makeDayContext(kNow, 0));
  EXPECT_EQ(1u, c.done);
  EXPECT_EQ(4u, c.total);  // late, due, pin + the one finished today
  EXPECT_EQ(1u, c.overdue);
  EXPECT_EQ(3, c.oldestOverdueDays);
}

TEST(PlannerStats, OldestOverdueIsTheLargestGap) {
  TaskVec tasks;
  tasks.push_back(make("a", kToday - 1));
  tasks.push_back(make("b", kToday - 9));
  tasks.push_back(make("c", kToday - 4));
  const PlannerCounts c = plannerCounts(tasks, makeDayContext(kNow, 0));
  EXPECT_EQ(3u, c.overdue);
  EXPECT_EQ(9, c.oldestOverdueDays);
}

TEST(PlannerStats, PinnedOverdueTaskCountsAsOverdue) {
  TaskVec tasks;
  tasks.push_back(make("p", kToday - 2, true));
  const PlannerCounts c = plannerCounts(tasks, makeDayContext(kNow, 0));
  EXPECT_EQ(1u, c.overdue);
  EXPECT_EQ(2, c.oldestOverdueDays);
}

TEST(PlannerStats, WithoutAClockOnlyPinnedTasksCount) {
  TaskVec tasks;
  tasks.push_back(make("late", 100));
  tasks.push_back(make("pin", -1, true));
  const PlannerCounts c = plannerCounts(tasks, makeDayContext(0, 0));
  EXPECT_EQ(0u, c.done);
  EXPECT_EQ(1u, c.total);
  EXPECT_EQ(0u, c.overdue);
  EXPECT_EQ(0, c.oldestOverdueDays);
}

TEST(PlannerStats, DayBoundsFollowTheTimeZone) {
  int64_t from = 0;
  int64_t to = 0;
  const DayContext utc = makeDayContext(kNow, 0);
  dayBoundsUtc(utc, from, to);
  EXPECT_EQ(kToday * 86400, from);
  EXPECT_EQ(kToday * 86400 + 86400, to);

  const DayContext plus2 = makeDayContext(kNow, 2 * 3600);
  dayBoundsUtc(plus2, from, to);
  EXPECT_EQ(plus2.today * 86400 - 2 * 3600, from);
  EXPECT_EQ(86400, to - from);
  EXPECT_LE(from, kNow);
  EXPECT_GT(to, kNow);
}
