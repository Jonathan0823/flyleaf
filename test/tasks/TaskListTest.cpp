#include <gtest/gtest.h>

#include <algorithm>

#include "FakeRecordIo.h"
#include "TaskList.h"

using namespace tasks;
using R = TaskList::Result;

namespace {
constexpr int64_t kNow = 1'790'000'000;
}

TEST(TaskList, AddedTickedPinnedAndDeletedTasksSurviveARestart) {
  FakeRecordIo io;
  std::string a, b, c;
  {
    TaskList list(io);
    ASSERT_TRUE(list.load());
    ASSERT_EQ(list.add("one", false, 0, false, kNow, 1, &a), R::Ok);
    ASSERT_EQ(list.add("two", true, 20000, false, kNow + 1, 2, &b), R::Ok);
    ASSERT_EQ(list.add("three", false, 0, false, kNow + 2, 3, &c), R::Ok);
    ASSERT_EQ(list.setDone(a, true, kNow + 10), R::Ok);
    ASSERT_EQ(list.setPinned(b, true, kNow + 11), R::Ok);
    ASSERT_EQ(list.remove(c, kNow + 12), R::Ok);
  }
  TaskList again(io);
  ASSERT_TRUE(again.load());
  ASSERT_EQ(again.tasks().size(), 2u);
  const Task* ta = again.find(a);
  const Task* tb = again.find(b);
  ASSERT_TRUE(ta && tb);
  EXPECT_TRUE(ta->done);
  EXPECT_EQ(ta->doneAt, kNow + 10);
  EXPECT_TRUE(tb->pinned);
  EXPECT_EQ(tb->due, 20000);
  EXPECT_EQ(again.find(c), nullptr);
  // The deleted Task stays in the file as a tombstone.
  EXPECT_NE(io.files["/.flyleaf/tasks.jsonl"].find("\"del\""), std::string::npos);
}

TEST(TaskList, RefusesEmptyTitles) {
  FakeRecordIo io;
  TaskList list(io);
  ASSERT_TRUE(list.load());
  EXPECT_EQ(list.add("   ", false, 0, false, kNow, 1), R::BadTitle);
  EXPECT_TRUE(list.tasks().empty());
}

TEST(TaskList, CapsOpenTasksWithoutChangingAnything) {
  FakeRecordIo io;
  TaskList list(io);
  ASSERT_TRUE(list.load());
  std::string first;
  for (size_t i = 0; i < kMaxOpenTasks; ++i) {
    ASSERT_EQ(list.add("t", false, 0, false, kNow + i, static_cast<uint32_t>(i), i == 0 ? &first : nullptr), R::Ok);
  }
  EXPECT_EQ(list.openCount(), kMaxOpenTasks);
  const std::string before = io.files["/.flyleaf/tasks.jsonl"];
  EXPECT_EQ(list.add("one too many", false, 0, false, kNow + 9999, 9999), R::CapReached);
  EXPECT_EQ(io.files["/.flyleaf/tasks.jsonl"], before);
  EXPECT_EQ(list.openCount(), kMaxOpenTasks);

  // Ticking frees a place; un-ticking at the cap is refused too.
  ASSERT_EQ(list.setDone(first, true, kNow + 10000), R::Ok);
  EXPECT_EQ(list.add("fits now", false, 0, false, kNow + 10001, 10001), R::Ok);
  EXPECT_EQ(list.setDone(first, false, kNow + 10002), R::CapReached);
  EXPECT_TRUE(list.find(first)->done);
}

TEST(TaskList, DeletedTasksDoNotCountTowardsTheCap) {
  FakeRecordIo io;
  TaskList list(io);
  ASSERT_TRUE(list.load());
  std::string id;
  ASSERT_EQ(list.add("x", false, 0, false, kNow, 1, &id), R::Ok);
  ASSERT_EQ(list.remove(id, kNow + 1), R::Ok);
  EXPECT_EQ(list.openCount(), 0u);
  EXPECT_EQ(list.setDone(id, true, kNow + 2), R::NotFound);
}

TEST(TaskList, WorksWithoutAClock) {
  FakeRecordIo io;
  TaskList list(io);
  ASSERT_TRUE(list.load());
  std::string id;
  ASSERT_EQ(list.add("no clock", false, 0, true, 0, 7, &id), R::Ok);
  ASSERT_EQ(list.remove(id, 0), R::Ok);
  EXPECT_TRUE(list.tasks().empty());
  TaskList again(io);
  ASSERT_TRUE(again.load());
  EXPECT_TRUE(again.tasks().empty());
}

TEST(TaskList, KeepsTheOldFileWhenASaveIsCut) {
  FakeRecordIo io;
  TaskList list(io);
  ASSERT_TRUE(list.load());
  std::string id;
  ASSERT_EQ(list.add("keep me", false, 0, false, kNow, 1, &id), R::Ok);
  const std::string before = io.files["/.flyleaf/tasks.jsonl"];
  io.partialWriteBytes = 10;
  EXPECT_EQ(list.setDone(id, true, kNow + 1), R::IoError);
  EXPECT_EQ(io.files["/.flyleaf/tasks.jsonl"], before);
  EXPECT_FALSE(list.find(id)->done);
}

TEST(TaskList, NewerSchemaTasksAreShownButNeverOverwritten) {
  FakeRecordIo io;
  const std::string id = "0123456789ABCDEF";
  io.files["/.flyleaf/tasks.jsonl"] =
      "{\"id\":\"" + id + "\",\"t\":\"task\",\"v\":3,\"c\":1790000000,\"u\":1790000000,\"title\":\"future\"}\n";
  const std::string before = io.files["/.flyleaf/tasks.jsonl"];
  TaskList list(io);
  ASSERT_TRUE(list.load());
  ASSERT_EQ(list.tasks().size(), 1u);
  EXPECT_EQ(list.setDone(id, true, kNow), R::NewerSchema);
  EXPECT_EQ(io.files["/.flyleaf/tasks.jsonl"], before);
}

TEST(TaskList, OutOfMemoryIsReportedNotFatal) {
  FakeRecordIo io;
  TaskList list(io);
  ASSERT_TRUE(list.load());
  ASSERT_EQ(list.add("one", false, 0, false, kNow, 1), R::Ok);
  records::psram::hostAllocBudget() = 0;
  EXPECT_NE(list.add("two", false, 0, false, kNow + 1, 2), R::Ok);
  records::psram::hostAllocBudget() = -1;
  // The file is intact: reopening shows what was saved before.
  TaskList again(io);
  ASSERT_TRUE(again.load());
  EXPECT_GE(again.tasks().size(), 1u);
}

TEST(TaskList, UnreadableFileRefusesEdits) {
  FakeRecordIo io;
  io.failReads = true;
  TaskList list(io);
  EXPECT_FALSE(list.load());
  EXPECT_EQ(list.add("x", false, 0, false, kNow, 1), R::IoError);
}

TEST(TaskList, AnUnchangedDoneKeepsTheCompletionTime) {
  FakeRecordIo io;
  TaskList list(io);
  ASSERT_TRUE(list.load());
  std::string id;
  ASSERT_EQ(list.add("one", false, 0, false, kNow, 1, &id), R::Ok);
  ASSERT_EQ(list.setDone(id, true, kNow + 10), R::Ok);
  TaskEdit edit;
  edit.title = "renamed";
  edit.done = true;
  ASSERT_EQ(list.update(id, edit, kNow + 99999), R::Ok);
  EXPECT_EQ(list.find(id)->doneAt, kNow + 10);
  EXPECT_EQ(list.find(id)->updated, kNow + 99999);
}

TEST(TaskList, ASaveNeverLowersTheStoredUpdateTime) {
  FakeRecordIo io;
  TaskList list(io);
  ASSERT_TRUE(list.load());
  std::string id;
  ASSERT_EQ(list.add("one", false, 0, false, kNow, 1, &id), R::Ok);
  ASSERT_EQ(list.setPinned(id, true, 0), R::Ok);  // the clock went unset
  EXPECT_EQ(list.find(id)->updated, kNow);
  ASSERT_EQ(list.setDone(id, true, 0), R::Ok);
  EXPECT_EQ(list.find(id)->updated, kNow);
}

// --- Recurring Tasks --------------------------------------------------------------------

namespace {
const DayContext kCtx = makeDayContext(kNow, 0);

std::string addRecurring(TaskList& list, const RepeatRule& rule, bool hasDue, int64_t due, int64_t now = kNow) {
  std::string id;
  EXPECT_EQ(list.add("water plants", hasDue, due, false, now, 7, &id), R::Ok);
  TaskEdit edit;
  edit.rep = rule;
  if (hasDue) {
    edit.setDue = true;
    edit.hasDue = true;
    edit.due = due;
  }
  EXPECT_EQ(list.update(id, edit, now + 1, kCtx), R::Ok);
  return id;
}
RepeatRule every3() { return RepeatRule{RepeatRule::Kind::Every, 3, 0, 0}; }
}  // namespace

TEST(TaskListRecurring, TickingANormalTaskMarksItDone) {
  FakeRecordIo io;
  TaskList list(io);
  ASSERT_TRUE(list.load());
  std::string id;
  ASSERT_EQ(list.add("one", true, kCtx.today, false, kNow, 1, &id), R::Ok);
  std::optional<int64_t> newDue;
  ASSERT_EQ(list.tick(id, kCtx, &newDue), R::Ok);
  EXPECT_FALSE(newDue.has_value());
  EXPECT_TRUE(list.find(id)->done);
  EXPECT_EQ(list.find(id)->doneAt, kNow);
}

TEST(TaskListRecurring, TickingARecurringTaskRollsItsDueDateAndStaysOpen) {
  FakeRecordIo io;
  TaskList list(io);
  ASSERT_TRUE(list.load());
  const std::string id = addRecurring(list, every3(), true, kCtx.today);
  ASSERT_EQ(list.setPinned(id, true, kNow + 2), R::Ok);
  std::optional<int64_t> newDue;
  ASSERT_EQ(list.tick(id, kCtx, &newDue), R::Ok);
  const Task* t = list.find(id);
  ASSERT_TRUE(t);
  EXPECT_FALSE(t->done);
  EXPECT_EQ(t->due, kCtx.today + 3);
  ASSERT_TRUE(newDue.has_value());
  EXPECT_EQ(*newDue, kCtx.today + 3);
  EXPECT_FALSE(t->pinned);
  EXPECT_EQ(t->doneAt, kNow);
  EXPECT_TRUE(t->rep.active());
  EXPECT_EQ(t->version, 2u);
}

TEST(TaskListRecurring, TickingAnOverdueTaskCollapsesTheMissedOccurrences) {
  FakeRecordIo io;
  TaskList list(io);
  ASSERT_TRUE(list.load());
  const std::string id = addRecurring(list, RepeatRule{RepeatRule::Kind::Every, 1, 0, 0}, true, kCtx.today - 10);
  ASSERT_EQ(list.tick(id, kCtx), R::Ok);
  EXPECT_EQ(list.find(id)->due, kCtx.today + 1);
}

TEST(TaskListRecurring, TickingEarlyMovesPastTheCurrentOccurrence) {
  FakeRecordIo io;
  TaskList list(io);
  ASSERT_TRUE(list.load());
  const std::string id = addRecurring(list, every3(), true, kCtx.today + 2);
  ASSERT_EQ(list.tick(id, kCtx), R::Ok);
  EXPECT_EQ(list.find(id)->due, kCtx.today + 5);
}

TEST(TaskListRecurring, NoClockRefusesTheTickAndChangesNothing) {
  FakeRecordIo io;
  TaskList list(io);
  ASSERT_TRUE(list.load());
  const std::string id = addRecurring(list, every3(), true, kCtx.today);
  const std::string before = io.files["/.flyleaf/tasks.jsonl"];
  EXPECT_EQ(list.tick(id, makeDayContext(0, 0)), R::NoClock);
  EXPECT_EQ(io.files["/.flyleaf/tasks.jsonl"], before);
  // A normal Task still ticks without a clock, as setDone does.
  std::string plain;
  ASSERT_EQ(list.add("plain", false, 0, false, 0, 9, &plain), R::Ok);
  EXPECT_EQ(list.tick(plain, makeDayContext(0, 0)), R::Ok);
  EXPECT_TRUE(list.find(plain)->done);
}

TEST(TaskListRecurring, ARestartReloadsTheSameTaskWithoutDuplicates) {
  FakeRecordIo io;
  std::string id;
  int64_t due = 0;
  {
    TaskList list(io);
    ASSERT_TRUE(list.load());
    id = addRecurring(list, every3(), true, kCtx.today);
    ASSERT_EQ(list.tick(id, kCtx), R::Ok);
    due = list.find(id)->due;
  }
  TaskList again(io);
  ASSERT_TRUE(again.load());
  ASSERT_EQ(again.tasks().size(), 1u);
  const Task* t = again.find(id);
  ASSERT_TRUE(t);
  EXPECT_EQ(t->due, due);
  EXPECT_EQ(t->rep.every, 3);
  EXPECT_FALSE(t->done);
  EXPECT_EQ(again.openCount(), 1u);
  const std::string& file = io.files["/.flyleaf/tasks.jsonl"];
  EXPECT_EQ(std::count(file.begin(), file.end(), '\n'), 1);
  EXPECT_NE(file.find("\"v\":2"), std::string::npos);
}

TEST(TaskListRecurring, ARuleOnATaskWithoutADueDateGivesItTheFirstOccurrenceFromToday) {
  FakeRecordIo io;
  TaskList list(io);
  ASSERT_TRUE(list.load());
  const std::string id = addRecurring(list, RepeatRule{RepeatRule::Kind::Weekdays, 0, 1u << 3, 0}, false, 0);
  const Task* t = list.find(id);
  ASSERT_TRUE(t->hasDue);
  EXPECT_GE(t->due, kCtx.today);
  EXPECT_LT(t->due, kCtx.today + 7);
  EXPECT_EQ(weekdayOfDay(t->due), 3);
}

TEST(TaskListRecurring, ARuleWithoutAClockOnATaskWithoutADueDateIsRefused) {
  FakeRecordIo io;
  TaskList list(io);
  ASSERT_TRUE(list.load());
  std::string id;
  ASSERT_EQ(list.add("x", false, 0, false, kNow, 1, &id), R::Ok);
  const std::string before = io.files["/.flyleaf/tasks.jsonl"];
  TaskEdit edit;
  edit.rep = every3();
  EXPECT_EQ(list.update(id, edit, kNow + 1, makeDayContext(0, 0)), R::NoClock);
  EXPECT_EQ(io.files["/.flyleaf/tasks.jsonl"], before);
}

TEST(TaskListRecurring, ClearingTheRuleTurnsItBackIntoANormalTask) {
  FakeRecordIo io;
  TaskList list(io);
  ASSERT_TRUE(list.load());
  const std::string id = addRecurring(list, every3(), true, kCtx.today);
  TaskEdit off;
  off.rep = RepeatRule{};
  ASSERT_EQ(list.update(id, off, kNow + 5, kCtx), R::Ok);
  EXPECT_FALSE(list.find(id)->rep.active());
  EXPECT_EQ(list.find(id)->version, 1u);
  ASSERT_EQ(list.tick(id, kCtx), R::Ok);
  EXPECT_TRUE(list.find(id)->done);
}

TEST(TaskListRecurring, DoneThroughUpdateRollsForwardLikeATick) {
  FakeRecordIo io;
  TaskList list(io);
  ASSERT_TRUE(list.load());
  const std::string id = addRecurring(list, every3(), true, kCtx.today);
  TaskEdit edit;
  edit.done = true;
  ASSERT_EQ(list.update(id, edit, kNow + 9, kCtx), R::Ok);
  EXPECT_FALSE(list.find(id)->done);
  EXPECT_EQ(list.find(id)->due, kCtx.today + 3);
  EXPECT_EQ(list.find(id)->doneAt, kNow + 9);
  // Without a clock the roll is refused.
  EXPECT_EQ(list.update(id, edit, kNow + 10, makeDayContext(0, 0)), R::NoClock);
  EXPECT_EQ(list.find(id)->due, kCtx.today + 3);
}

TEST(TaskListRecurring, AMalformedRuleStaysAnOrdinaryTaskAndSurvivesUnrelatedEditsByteForByte) {
  FakeRecordIo io;
  const std::string id = "0123456789ABCDEF";
  io.files["/.flyleaf/tasks.jsonl"] = "{\"id\":\"" + id +
                                      "\",\"t\":\"task\",\"v\":2,\"c\":1790000000,\"u\":1790000000,\"title\":\"x\","
                                      "\"due\":\"2026-12-08\",\"rep\":{\"every\":0}}\n";
  TaskList list(io);
  ASSERT_TRUE(list.load());
  EXPECT_FALSE(list.find(id)->rep.active());
  ASSERT_EQ(list.setPinned(id, true, kNow), R::Ok);
  EXPECT_NE(io.files["/.flyleaf/tasks.jsonl"].find(R"("rep":{"every":0})"), std::string::npos);
  ASSERT_EQ(list.tick(id, kCtx), R::Ok);
  EXPECT_TRUE(list.find(id)->done);
}

TEST(TaskListRecurring, AddedTasksAreV1UntilTheyGetARule) {
  FakeRecordIo io;
  TaskList list(io);
  ASSERT_TRUE(list.load());
  std::string id;
  ASSERT_EQ(list.add("one", false, 0, false, kNow, 1, &id), R::Ok);
  EXPECT_NE(io.files["/.flyleaf/tasks.jsonl"].find("\"v\":1"), std::string::npos);
  EXPECT_EQ(io.files["/.flyleaf/tasks.jsonl"].find("\"v\":2"), std::string::npos);
}

TEST(TaskListRecurring, ARecurringTaskCountsTowardTheOpenCap) {
  FakeRecordIo io;
  TaskList list(io);
  ASSERT_TRUE(list.load());
  const std::string id = addRecurring(list, every3(), true, kCtx.today);
  ASSERT_EQ(list.tick(id, kCtx), R::Ok);
  EXPECT_EQ(list.openCount(), 1u);
}

TEST(TaskListRecurring, ARuleOnADoneTaskReopensIt) {
  FakeRecordIo io;
  TaskList list(io);
  ASSERT_TRUE(list.load());
  std::string id;
  ASSERT_EQ(list.add("x", true, kCtx.today, false, kNow, 1, &id), R::Ok);
  ASSERT_EQ(list.setDone(id, true, kNow + 1), R::Ok);
  TaskEdit edit;
  edit.rep = every3();
  ASSERT_EQ(list.update(id, edit, kNow + 2, kCtx), R::Ok);
  EXPECT_FALSE(list.find(id)->done);
  EXPECT_EQ(list.find(id)->doneAt, 0);
  EXPECT_TRUE(list.find(id)->rep.active());
}

TEST(TaskListRecurring, ARuleOnADoneTaskAtTheOpenCapIsRefused) {
  FakeRecordIo io;
  TaskList list(io);
  ASSERT_TRUE(list.load());
  std::string doneId;
  ASSERT_EQ(list.add("x", true, kCtx.today, false, kNow, 1, &doneId), R::Ok);
  ASSERT_EQ(list.setDone(doneId, true, kNow + 1), R::Ok);
  for (size_t i = 0; i < kMaxOpenTasks; ++i) {
    ASSERT_EQ(list.add("t", false, 0, false, kNow + 10 + i, static_cast<uint32_t>(i + 10)), R::Ok);
  }
  const std::string before = io.files["/.flyleaf/tasks.jsonl"];
  TaskEdit edit;
  edit.rep = every3();
  EXPECT_EQ(list.update(doneId, edit, kNow + 2, kCtx), R::CapReached);
  EXPECT_EQ(io.files["/.flyleaf/tasks.jsonl"], before);
}

TEST(TaskListRecurring, AddingWithARuleIsOneWriteAtV2) {
  FakeRecordIo io;
  TaskList list(io);
  ASSERT_TRUE(list.load());
  std::string id;
  ASSERT_EQ(list.add("x", false, 0, false, kNow, 1, &id, every3(), kCtx), R::Ok);
  const std::string file = io.files["/.flyleaf/tasks.jsonl"];
  EXPECT_EQ(std::count(file.begin(), file.end(), '\n'), 1);
  EXPECT_NE(file.find("\"v\":2"), std::string::npos);
  EXPECT_EQ(file.find("\"del\""), std::string::npos);
  ASSERT_TRUE(list.find(id)->rep.active());
  EXPECT_EQ(list.find(id)->due, kCtx.today);
}

TEST(TaskListRecurring, AddingARuleWithoutDueOrClockWritesNothing) {
  FakeRecordIo io;
  TaskList list(io);
  ASSERT_TRUE(list.load());
  EXPECT_EQ(list.add("x", false, 0, false, kNow, 1, nullptr, every3(), makeDayContext(0, 0)), R::NoClock);
  EXPECT_TRUE(io.files["/.flyleaf/tasks.jsonl"].empty());
}

TEST(TaskListRecurring, OnlyTheRecurringLineIsV2ThePlainOnesStayV1) {
  FakeRecordIo io;
  TaskList list(io);
  ASSERT_TRUE(list.load());
  ASSERT_EQ(list.add("plain", false, 0, false, kNow, 1), R::Ok);
  ASSERT_EQ(list.add("rec", true, kCtx.today, false, kNow + 1, 2, nullptr, every3(), kCtx), R::Ok);
  ASSERT_EQ(list.add("plain2", false, 0, false, kNow + 2, 3), R::Ok);
  const std::string file = io.files["/.flyleaf/tasks.jsonl"];
  EXPECT_EQ(std::count(file.begin(), file.end(), '\n'), 3);
  size_t v2 = 0;
  for (size_t p = file.find("\"v\":2"); p != std::string::npos; p = file.find("\"v\":2", p + 1)) ++v2;
  EXPECT_EQ(v2, 1u);
}

TEST(TaskListRecurring, ATickWithTheClockSetBackNeverLowersTheUpdateTime) {
  FakeRecordIo io;
  TaskList list(io);
  ASSERT_TRUE(list.load());
  const std::string id = addRecurring(list, every3(), true, kCtx.today);
  const int64_t stored = list.find(id)->updated;
  const DayContext earlier = makeDayContext(kNow - 100, 0);
  ASSERT_EQ(list.tick(id, earlier), R::Ok);
  const Task* t = list.find(id);
  ASSERT_TRUE(t);
  EXPECT_EQ(t->updated, stored);
  EXPECT_EQ(t->doneAt, kNow - 100);  // the tick time itself is not moved
}

TEST(TaskListRecurring, ATickPastTheLastStorableDayIsRefusedAndChangesNothing) {
  FakeRecordIo io;
  TaskList list(io);
  ASSERT_TRUE(list.load());
  const int64_t last = dayOfCivil(9999, 12, 31);
  const std::string id = addRecurring(list, every3(), true, last);
  const std::string before = io.files["/.flyleaf/tasks.jsonl"];
  EXPECT_EQ(list.tick(id, kCtx), R::DueOutOfRange);
  EXPECT_EQ(io.files["/.flyleaf/tasks.jsonl"], before);
  EXPECT_EQ(list.find(id)->due, last);
}

// --- Undoing a recurring tick --------------------------------------------------------------

TEST(TaskListRecurring, UntickPutsTheDueDateAndPinBackAndClearsTheTickTime) {
  FakeRecordIo io;
  TaskList list(io);
  ASSERT_TRUE(list.load());
  const std::string id = addRecurring(list, every3(), true, kCtx.today - 2);  // overdue
  ASSERT_EQ(list.setPinned(id, true, kNow + 2), R::Ok);
  ASSERT_EQ(list.tick(id, kCtx), R::Ok);
  ASSERT_TRUE(tickedToday(*list.find(id), kCtx));
  ASSERT_EQ(list.untick(id, kCtx), R::Ok);
  const Task* t = list.find(id);
  ASSERT_TRUE(t);
  EXPECT_EQ(t->due, kCtx.today - 2);  // overdue again
  EXPECT_TRUE(t->pinned);
  EXPECT_EQ(t->doneAt, 0);
  EXPECT_FALSE(t->done);
  EXPECT_TRUE(t->rep.active());
  EXPECT_FALSE(tickedToday(*t, kCtx));
  EXPECT_EQ(list.untick(id, kCtx), R::NotFound);  // nothing left to undo
}

TEST(TaskListRecurring, UntickingATickThatAddedTheRuleKeepsADueDate) {
  FakeRecordIo io;
  TaskList list(io);
  ASSERT_TRUE(list.load());
  std::string id;
  ASSERT_EQ(list.add("plain", false, 0, false, kNow, 1, &id), R::Ok);
  TaskEdit edit;
  edit.rep = every3();
  edit.done = true;
  ASSERT_EQ(list.update(id, edit, kNow + 1, kCtx), R::Ok);
  ASSERT_TRUE(tickedToday(*list.find(id), kCtx));
  ASSERT_EQ(list.untick(id, kCtx), R::Ok);
  const Task* t = list.find(id);
  ASSERT_TRUE(t);
  EXPECT_TRUE(t->rep.active());
  EXPECT_TRUE(t->hasDue);  // a recurring Task always has one: due today, as if the rule had been set alone
  EXPECT_EQ(t->due, kCtx.today);
}

TEST(TaskListRecurring, UntickSurvivesARestart) {
  FakeRecordIo io;
  std::string id;
  {
    TaskList list(io);
    ASSERT_TRUE(list.load());
    id = addRecurring(list, every3(), true, kCtx.today);
    ASSERT_EQ(list.tick(id, kCtx), R::Ok);
  }
  TaskList again(io);
  ASSERT_TRUE(again.load());
  ASSERT_TRUE(tickedToday(*again.find(id), kCtx));
  ASSERT_EQ(again.untick(id, kCtx), R::Ok);
  EXPECT_EQ(again.find(id)->due, kCtx.today);
}

TEST(TaskListRecurring, OnlyTheLatestTickIsUndone) {
  FakeRecordIo io;
  TaskList list(io);
  ASSERT_TRUE(list.load());
  const std::string id = addRecurring(list, every3(), true, kCtx.today);
  ASSERT_EQ(list.tick(id, kCtx), R::Ok);  // today -> today + 3
  const DayContext later = makeDayContext(kNow + 60, 0);
  ASSERT_EQ(list.tick(id, later), R::Ok);  // today + 3 -> today + 6
  ASSERT_EQ(list.untick(id, later), R::Ok);
  EXPECT_EQ(list.find(id)->due, kCtx.today + 3);
}

TEST(TaskListRecurring, AnUntickOnAnotherDayIsRefused) {
  FakeRecordIo io;
  TaskList list(io);
  ASSERT_TRUE(list.load());
  const std::string id = addRecurring(list, every3(), true, kCtx.today);
  ASSERT_EQ(list.tick(id, kCtx), R::Ok);
  const DayContext tomorrow = makeDayContext(kNow + 86400, 0);
  EXPECT_FALSE(tickedToday(*list.find(id), tomorrow));
  const std::string before = io.files["/.flyleaf/tasks.jsonl"];
  EXPECT_EQ(list.untick(id, tomorrow), R::NotFound);
  EXPECT_EQ(io.files["/.flyleaf/tasks.jsonl"], before);
}

TEST(TaskListRecurring, ChangingTheDueDateOrRuleAfterATickDropsTheUndo) {
  FakeRecordIo io;
  TaskList list(io);
  ASSERT_TRUE(list.load());
  const std::string a = addRecurring(list, every3(), true, kCtx.today);
  ASSERT_EQ(list.tick(a, kCtx), R::Ok);
  TaskEdit due;
  due.setDue = true;
  due.hasDue = true;
  due.due = kCtx.today + 10;
  ASSERT_EQ(list.update(a, due, kNow + 5, kCtx), R::Ok);
  EXPECT_FALSE(tickedToday(*list.find(a), kCtx));
  EXPECT_EQ(list.untick(a, kCtx), R::NotFound);

  const std::string b = addRecurring(list, every3(), true, kCtx.today);
  ASSERT_EQ(list.tick(b, kCtx), R::Ok);
  ASSERT_EQ(list.setDue(b, true, kCtx.today + 9, kNow + 5), R::Ok);
  EXPECT_FALSE(tickedToday(*list.find(b), kCtx));

  const std::string c = addRecurring(list, every3(), true, kCtx.today);
  ASSERT_EQ(list.tick(c, kCtx), R::Ok);
  TaskEdit rule;
  rule.rep = RepeatRule{RepeatRule::Kind::Every, 7, 0, 0};
  ASSERT_EQ(list.update(c, rule, kNow + 5, kCtx), R::Ok);
  EXPECT_FALSE(tickedToday(*list.find(c), kCtx));
}

TEST(TaskListRecurring, ATaskTickedTodayShowsUnderDoneNotAsOpen) {
  FakeRecordIo io;
  TaskList list(io);
  ASSERT_TRUE(list.load());
  const std::string id = addRecurring(list, every3(), true, kCtx.today);
  ASSERT_EQ(list.setPinned(id, true, kNow + 2), R::Ok);
  ASSERT_EQ(list.tick(id, kCtx), R::Ok);
  ASSERT_EQ(list.setPinned(id, true, kNow + 3), R::Ok);  // pinned again after the tick: still only under Done
  const auto& all = list.tasks();
  EXPECT_TRUE(todayRows(all, kCtx).empty());
  EXPECT_TRUE(allOpenRows(all, kCtx).empty());
  EXPECT_EQ(allOpenRows(all).size(), 1u);  // without a Day (the Focus picker) it is still open
  EXPECT_EQ(recentDoneRows(all, kCtx, 0).size(), 1u);
  EXPECT_EQ(recentDoneRows(all, kCtx, kDoneVisibleDays).size(), 1u);
  EXPECT_TRUE(recentDoneRows(all, makeDayContext(kNow + 86400, 0), kDoneVisibleDays).empty());
  EXPECT_EQ(list.openCount(), 1u);  // still counts toward the open cap
}
