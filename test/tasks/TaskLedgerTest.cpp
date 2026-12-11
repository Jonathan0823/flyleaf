#include <gtest/gtest.h>

#include "TaskLedger.h"

using namespace tasks;

namespace {

constexpr int64_t kNow = 1'790'000'000;  // some instant in 2026 (UTC)
constexpr int64_t kToday = kNow / 86400;

const DetailLabels kEnglish = {
    "1 day late",      "%d days late", "repeats every day", "repeats every %d days", "repeats weekly",
    "repeats monthly", "pinned"};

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

TEST(TaskLedger, EmptyListHasEmptySections) {
  const TaskVec tasks;
  LedgerSections s;
  ASSERT_TRUE(ledgerSections(tasks, makeDayContext(kNow, 0), s));
  EXPECT_TRUE(s.overdue.empty());
  EXPECT_TRUE(s.today.empty());
  EXPECT_TRUE(s.done.empty());
}

TEST(TaskLedger, SplitsOverdueTodayAndDoneToday) {
  TaskVec tasks;
  tasks.push_back(make("late", kToday - 3));
  tasks.push_back(make("due", kToday));
  tasks.push_back(make("later", kToday + 5));  // not on Today
  tasks.push_back(make("finished", kToday, false, true, kNow - 60));
  LedgerSections s;
  ASSERT_TRUE(ledgerSections(tasks, makeDayContext(kNow, 0), s));
  ASSERT_EQ(1u, s.overdue.size());
  EXPECT_EQ(0u, s.overdue[0]);
  ASSERT_EQ(1u, s.today.size());
  EXPECT_EQ(1u, s.today[0]);
  ASSERT_EQ(1u, s.done.size());
  EXPECT_EQ(3u, s.done[0]);
}

TEST(TaskLedger, PinnedTasksJoinTheTodaySectionAfterTheDueOnes) {
  TaskVec tasks;
  tasks.push_back(make("pin", -1, true));
  tasks.push_back(make("due", kToday));
  LedgerSections s;
  ASSERT_TRUE(ledgerSections(tasks, makeDayContext(kNow, 0), s));
  ASSERT_EQ(2u, s.today.size());
  EXPECT_EQ(1u, s.today[0]);
  EXPECT_EQ(0u, s.today[1]);
}

TEST(TaskLedger, WithoutAClockOnlyPinnedTasksShowAndNothingIsOverdue) {
  TaskVec tasks;
  tasks.push_back(make("late", 100));
  tasks.push_back(make("pin", -1, true));
  LedgerSections s;
  ASSERT_TRUE(ledgerSections(tasks, DayContext{}, s));
  EXPECT_TRUE(s.overdue.empty());
  ASSERT_EQ(1u, s.today.size());
  EXPECT_EQ(1u, s.today[0]);
}

TEST(TaskLedger, OutOfMemoryLeavesTheSectionsEmpty) {
  TaskVec tasks;
  tasks.push_back(make("late", kToday - 3));
  tasks.push_back(make("due", kToday));
  records::psram::hostAllocBudget() = 0;
  LedgerSections s;
  const bool ok = ledgerSections(tasks, makeDayContext(kNow, 0), s);
  records::psram::hostAllocBudget() = -1;
  EXPECT_FALSE(ok);
  EXPECT_TRUE(s.overdue.empty());
  EXPECT_TRUE(s.today.empty());
  EXPECT_TRUE(s.done.empty());
}

TEST(TaskLedger, TasksThatCannotShowNeedNoMemory) {
  TaskVec tasks;
  for (int i = 0; i < 500; ++i) tasks.push_back(make("later", kToday + 5));  // future, unpinned: no rows
  records::psram::hostAllocBudget() = 0;
  LedgerSections s;
  const bool ok = ledgerSections(tasks, makeDayContext(kNow, 0), s);
  records::psram::hostAllocBudget() = -1;
  EXPECT_TRUE(ok);
  EXPECT_TRUE(s.overdue.empty());
  EXPECT_TRUE(s.today.empty());
  EXPECT_TRUE(s.done.empty());
}

TEST(TaskLedger, DetailNamesHowLateAnOverdueTaskIs) {
  const DayContext ctx = makeDayContext(kNow, 0);
  EXPECT_EQ("3 days late", taskDetail(make("a", kToday - 3), ctx, "Mon 7 Dec", kEnglish));
  EXPECT_EQ("1 day late", taskDetail(make("a", kToday - 1), ctx, "Mon 7 Dec", kEnglish));
}

TEST(TaskLedger, DetailShowsTheDueTextWhenNotOverdue) {
  const DayContext ctx = makeDayContext(kNow, 0);
  EXPECT_EQ("Fri 11 Dec", taskDetail(make("a", kToday), ctx, "Fri 11 Dec", kEnglish));
  EXPECT_EQ("", taskDetail(make("a"), ctx, "", kEnglish));
}

TEST(TaskLedger, DetailJoinsLateRepeatAndPinnedWithADot) {
  const DayContext ctx = makeDayContext(kNow, 0);
  Task t = make("a", kToday - 3, true);
  t.rep.kind = RepeatRule::Kind::Every;
  t.rep.every = 3;
  EXPECT_EQ("3 days late \xC2\xB7 repeats every 3 days \xC2\xB7 pinned", taskDetail(t, ctx, "x", kEnglish));
}

TEST(TaskLedger, DetailDescribesEachKindOfRepeat) {
  const DayContext ctx = makeDayContext(kNow, 0);
  Task t = make("a");
  t.rep.kind = RepeatRule::Kind::Every;
  t.rep.every = 1;
  EXPECT_EQ("repeats every day", taskDetail(t, ctx, "", kEnglish));
  t.rep.kind = RepeatRule::Kind::Weekdays;
  t.rep.weekdays = 1;
  EXPECT_EQ("repeats weekly", taskDetail(t, ctx, "", kEnglish));
  t.rep.kind = RepeatRule::Kind::MonthDay;
  t.rep.monthDay = 5;
  EXPECT_EQ("repeats monthly", taskDetail(t, ctx, "", kEnglish));
}

TEST(TaskLedger, ADoneTaskIsNeverLateOrPinned) {
  const DayContext ctx = makeDayContext(kNow, 0);
  const Task t = make("a", kToday - 2, true, true, kNow - 60);
  EXPECT_EQ("Wed 9 Dec", taskDetail(t, ctx, "Wed 9 Dec", kEnglish));
}

TEST(TaskLedger, ABadTranslatedFormatFallsBackToEnglish) {
  const DayContext ctx = makeDayContext(kNow, 0);
  DetailLabels bad = kEnglish;
  bad[kLate] = "%s days late";
  EXPECT_EQ("3 days late", taskDetail(make("a", kToday - 3), ctx, "", bad));
}
