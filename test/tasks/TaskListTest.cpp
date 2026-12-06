#include <gtest/gtest.h>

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
      "{\"id\":\"" + id + "\",\"t\":\"task\",\"v\":2,\"c\":1790000000,\"u\":1790000000,\"title\":\"future\"}\n";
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
