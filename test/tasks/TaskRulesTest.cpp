#include <gtest/gtest.h>

#include "TaskRules.h"

using namespace tasks;

namespace {

constexpr int64_t kDay0 = 1'790'000'000 / 86400;  // some Day in 2026 (UTC)

Task make(const char* id, int64_t created, int64_t due = -1, bool pinned = false, bool done = false,
          int64_t doneAt = 0) {
  Task t;
  t.id = id;
  t.title = id;
  t.created = created;
  if (due >= 0) {
    t.hasDue = true;
    t.due = due;
  }
  t.pinned = pinned;
  t.done = done;
  t.doneAt = doneAt;
  return t;
}

std::vector<std::string> ids(const TaskVec& tasks, const std::vector<TodayRow>& rows) {
  std::vector<std::string> out;
  for (const auto& r : rows) out.emplace_back(tasks[r.index].id);
  return out;
}

}  // namespace

TEST(Days, DayChangedComparesTheDayNotTheTime) {
  const DayContext a = makeDayContext(1'790'000'000, 0);
  EXPECT_FALSE(dayChanged(a, makeDayContext(1'790'000'060, 0)));
  EXPECT_TRUE(dayChanged(a, makeDayContext(1'790'000'000 + 86400, 0)));
  EXPECT_TRUE(dayChanged(a, makeDayContext(0, 0)));  // the clock became unset
  EXPECT_TRUE(dayChanged(makeDayContext(0, 0), a));  // the clock became set
  EXPECT_FALSE(dayChanged(makeDayContext(0, 0), makeDayContext(5, 0)));
}

TEST(Days, RoundTripsAndRejectsImpossibleDates) {
  int64_t d = 0;
  ASSERT_TRUE(parseDay("1970-01-01", d));
  EXPECT_EQ(d, 0);
  ASSERT_TRUE(parseDay("2026-12-06", d));
  EXPECT_EQ(formatDay(d), "2026-12-06");
  ASSERT_TRUE(parseDay("2028-02-29", d));  // leap year
  EXPECT_EQ(formatDay(d), "2028-02-29");
  EXPECT_FALSE(parseDay("2027-02-29", d));
  EXPECT_FALSE(parseDay("2026-13-01", d));
  EXPECT_FALSE(parseDay("2026-00-10", d));
  EXPECT_FALSE(parseDay("2026-1-10", d));
  EXPECT_FALSE(parseDay("2026-01-1x", d));
  EXPECT_EQ(formatDay(parseDay("2026-03-01", d) ? d - 1 : 0), "2026-02-28");
}

TEST(Days, LocalMidnightRolloverFollowsTheTimeZone) {
  // 2026-12-06 16:59:59 UTC is still Dec 6 in UTC and in UTC-5 ...
  int64_t dec6 = 0;
  ASSERT_TRUE(parseDay("2026-12-06", dec6));
  const int64_t utcMidnight = dec6 * 86400;
  EXPECT_EQ(dayOf(utcMidnight + 86399, 0), dec6);
  EXPECT_EQ(dayOf(utcMidnight + 86400, 0), dec6 + 1);
  // UTC+7 (Jakarta): local midnight is 17:00 UTC the day before.
  const int32_t jakarta = 7 * 3600;
  EXPECT_EQ(dayOf(utcMidnight - 7 * 3600 - 1, jakarta), dec6 - 1);
  EXPECT_EQ(dayOf(utcMidnight - 7 * 3600, jakarta), dec6);
  // UTC-5: 04:59:59 UTC is still the previous local day.
  const int32_t newYork = -5 * 3600;
  EXPECT_EQ(dayOf(utcMidnight + 5 * 3600 - 1, newYork), dec6 - 1);
  EXPECT_EQ(dayOf(utcMidnight + 5 * 3600, newYork), dec6);
}

TEST(Days, ContextIsInvalidWhileTheClockIsUnset) {
  EXPECT_FALSE(makeDayContext(0, 0).valid);
  EXPECT_FALSE(makeDayContext(1'700'000'000, 0).valid);  // before 2026
  const DayContext c = makeDayContext(1'790'000'000, 3600);
  EXPECT_TRUE(c.valid);
  EXPECT_EQ(c.today, dayOf(1'790'000'000, 3600));
}

TEST(Today, OrdersOverdueThenDueTodayThenPinned) {
  const DayContext ctx = makeDayContext(1'790'000'000, 0);
  const int64_t t = ctx.today;
  TaskVec tasks = {
      make("pinnedNoDue", 1, -1, true),
      make("dueToday", 2, t),
      make("overdueNew", 3, t - 1),
      make("overdueOld", 4, t - 5),
      make("future", 5, t + 1),
      make("noDue", 6),
      make("pinnedFuture", 7, t + 3, true),
      make("doneToday", 8, t, false, true, 1'790'000'000),
  };
  EXPECT_EQ(ids(tasks, todayRows(tasks, ctx)),
            (std::vector<std::string>{"overdueOld", "overdueNew", "dueToday", "pinnedNoDue", "pinnedFuture"}));
}

TEST(Today, PinnedAndOverdueSitsInTheOverdueGroupOnce) {
  const DayContext ctx = makeDayContext(1'790'000'000, 0);
  TaskVec tasks = {make("a", 1, ctx.today - 2, true), make("b", 2, -1, true)};
  const auto rows = todayRows(tasks, ctx);
  ASSERT_EQ(rows.size(), 2u);
  EXPECT_EQ(rows[0].group, Group::Overdue);
  EXPECT_EQ(rows[1].group, Group::Pinned);
}

TEST(Today, TasksDueTodayBecomeOverdueAtLocalMidnight) {
  const int64_t noon = 1'790'000'000;
  TaskVec tasks = {make("a", 1, dayOf(noon, 0))};
  auto before = todayRows(tasks, makeDayContext(noon, 0));
  ASSERT_EQ(before.size(), 1u);
  EXPECT_EQ(before[0].group, Group::DueToday);
  const int64_t nextMidnight = (dayOf(noon, 0) + 1) * 86400;
  EXPECT_EQ(todayRows(tasks, makeDayContext(nextMidnight - 1, 0))[0].group, Group::DueToday);
  EXPECT_EQ(todayRows(tasks, makeDayContext(nextMidnight, 0))[0].group, Group::Overdue);
  // Tomorrow's task shows up on its own day, not before.
  TaskVec tomorrow = {make("t", 1, dayOf(noon, 0) + 1)};
  EXPECT_TRUE(todayRows(tomorrow, makeDayContext(nextMidnight - 1, 0)).empty());
  EXPECT_EQ(todayRows(tomorrow, makeDayContext(nextMidnight, 0)).size(), 1u);
}

TEST(Today, WithoutAClockOnlyPinnedTasksShow) {
  TaskVec tasks = {make("overdue", 1, 5), make("pinned", 2, -1, true)};
  EXPECT_EQ(ids(tasks, todayRows(tasks, makeDayContext(0, 0))), (std::vector<std::string>{"pinned"}));
}

TEST(Today, TiesGoToTheOlderTask) {
  const DayContext ctx = makeDayContext(1'790'000'000, 0);
  TaskVec tasks = {make("b", 9, ctx.today), make("a", 3, ctx.today)};
  EXPECT_EQ(ids(tasks, todayRows(tasks, ctx)), (std::vector<std::string>{"a", "b"}));
}

TEST(AllOpen, DuedFirstSoonestThenUndatedOldestFirst) {
  TaskVec tasks = {make("u2", 5), make("late", 1, 100), make("soon", 2, 50), make("u1", 3),
                   make("done", 4, 10, false, true, 5)};
  const auto rows = allOpenRows(tasks);
  std::vector<std::string> got;
  for (size_t i : rows) got.emplace_back(tasks[i].id);
  EXPECT_EQ(got, (std::vector<std::string>{"soon", "late", "u1", "u2"}));
}

TEST(RecentDone, TodayOnlyAndThirtyDayWindow) {
  const int64_t now = 1'790'000'000;
  const DayContext ctx = makeDayContext(now, 0);
  TaskVec tasks = {
      make("today", 1, -1, false, true, now - 100),
      make("d29", 2, -1, false, true, now - 29 * 86400),
      make("d31", 3, -1, false, true, now - 31 * 86400),
      make("unknown", 4, -1, false, true, 0),
      make("open", 5),
  };
  auto idsOf = [&](const std::vector<size_t>& rows) {
    std::vector<std::string> out;
    for (size_t i : rows) out.emplace_back(tasks[i].id);
    return out;
  };
  EXPECT_EQ(idsOf(recentDoneRows(tasks, ctx, 0)), (std::vector<std::string>{"today"}));
  EXPECT_EQ(idsOf(recentDoneRows(tasks, ctx, kDoneVisibleDays)), (std::vector<std::string>{"today", "d29"}));
  EXPECT_TRUE(recentDoneRows(tasks, makeDayContext(0, 0), kDoneVisibleDays).empty());
}

TEST(RecentDone, IsCappedAtTheMostRecent) {
  const int64_t now = 1'790'000'000;
  TaskVec tasks;
  for (int i = 0; i < 80; ++i) tasks.push_back(make(("t" + std::to_string(i)).c_str(), i, -1, false, true, now - i));
  const auto rows = recentDoneRows(tasks, makeDayContext(now, 0), 0);
  ASSERT_EQ(rows.size(), kMaxDoneShown);
  EXPECT_EQ(std::string(tasks[rows[0]].id), "t0");
}

TEST(RecentDone, TheCapNeverHidesARecurringTaskTickedToday) {
  const int64_t now = 1'790'000'000;
  TaskVec tasks;
  Task rec = make("rec", 0, 0);
  rec.rep = RepeatRule{RepeatRule::Kind::Every, 1, 0, 0};
  rec.doneAt = now - 3000;  // ticked before all the plain Tasks below
  rec.undoTick = rec.doneAt;
  tasks.push_back(rec);
  for (int i = 0; i < 80; ++i)
    tasks.push_back(make(("t" + std::to_string(i)).c_str(), i + 1, -1, false, true, now - i));
  const auto rows = recentDoneRows(tasks, makeDayContext(now, 0), 0);
  ASSERT_EQ(rows.size(), kMaxDoneShown + 1);
  EXPECT_EQ(std::string(tasks[rows.back()].id), "rec");
}

TEST(TaskRecord, BuildsParsesAndKeepsUnknownFieldsOnEdit) {
  int64_t due = 0;
  ASSERT_TRUE(parseDay("2026-12-07", due));
  const std::string id = "0123456789ABCDEF";
  std::string line = newTaskLine(id, 1'790'000'000, "Buy \"milk\"", true, due, true);
  Task t;
  ASSERT_TRUE(parseTask(line, t));
  EXPECT_EQ(t.title, "Buy \"milk\"");
  EXPECT_TRUE(t.hasDue);
  EXPECT_EQ(t.due, due);
  EXPECT_TRUE(t.pinned);
  EXPECT_FALSE(t.done);

  const std::string withExtra = records::setFields(line, {{"future", "{\"a\":1}"}});
  const std::string ticked = withDone(withExtra, true, 1'790'000'500);
  ASSERT_TRUE(parseTask(ticked, t));
  EXPECT_TRUE(t.done);
  EXPECT_EQ(t.doneAt, 1'790'000'500);
  EXPECT_EQ(t.updated, 1'790'000'500);
  EXPECT_NE(ticked.find("\"future\":{\"a\":1}"), std::string::npos);

  ASSERT_TRUE(parseTask(withDone(ticked, false, 1'790'000'600), t));
  EXPECT_FALSE(t.done);
  ASSERT_TRUE(parseTask(withPinned(line, false, 1'790'000'700), t));
  EXPECT_FALSE(t.pinned);
  ASSERT_TRUE(parseTask(withDue(line, false, 0, 1'790'000'800), t));
  EXPECT_FALSE(t.hasDue);
}

TEST(TaskRecord, DeletedOrForeignRecordsDoNotParse) {
  const std::string id = "0123456789ABCDEF";
  const std::string line = newTaskLine(id, 1'790'000'000, "x", false, 0, false);
  Task t;
  EXPECT_TRUE(parseTask(line, t));
  EXPECT_FALSE(parseTask(records::withDeleted(line, 1'790'000'001), t));
  EXPECT_FALSE(parseTask("{\"id\":\"0123456789ABCDEF\",\"t\":\"habit\",\"v\":1,\"c\":1,\"u\":1,\"title\":\"x\"}", t));
}

TEST(TaskRecord, TitlesAreTrimmedAndCut) {
  EXPECT_EQ(cleanTitle("  hi \n"), "hi");
  EXPECT_EQ(cleanTitle("   "), "");
  const std::string longTitle(500, 'a');
  EXPECT_EQ(cleanTitle(longTitle).size(), kMaxTitleBytes);
  std::string multi;
  for (int i = 0; i < 150; ++i) multi += "\xC3\xA9";  // 300 bytes
  const std::string cut = cleanTitle(multi);
  EXPECT_LE(cut.size(), kMaxTitleBytes);
  EXPECT_EQ(cut.size() % 2, 0u);  // never half a character
}

TEST(Cap, FiveHundredOpenTasksIsTheLimit) {
  EXPECT_TRUE(canOpenAnother(499));
  EXPECT_FALSE(canOpenAnother(500));
}

TEST(RecentDone, LeavesOutCompletionsFromAFutureDay) {
  const int64_t now = 1'790'000'000;
  TaskVec tasks = {make("today", 1, -1, false, true, now - 100), make("future", 2, -1, false, true, now + 2 * 86400)};
  const auto rows = recentDoneRows(tasks, makeDayContext(now, 0), 0);
  ASSERT_EQ(rows.size(), 1u);
  EXPECT_EQ(std::string(tasks[rows[0]].id), "today");
}
