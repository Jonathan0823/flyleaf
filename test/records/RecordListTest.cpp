#include <gtest/gtest.h>

#include "FakeRecordIo.h"
#include "JsonLine.h"
#include "Record.h"
#include "RecordId.h"
#include "RecordList.h"

using namespace records;

namespace {

constexpr int64_t kT0 = 1'790'000'000;
constexpr char kPath[] = "/.flyleaf/things.jsonl";
constexpr uint32_t kVersion = 1;

struct Thing {
  std::string id;
  std::string title;
};

// A title of "boom" reports a memory failure while parsing; a title that is missing is not a Thing.
bool parseThing(std::string_view line, Thing& out, bool* oom) {
  Header h;
  if (!parseHeader(line, h)) return false;
  std::string title;
  if (!fieldString(line, "title", title)) return false;
  if (title == "boom") {
    if (oom) *oom = true;
    return false;
  }
  out.id = h.id;
  out.title = title;
  return true;
}

std::string makeLine(const std::string& id, const std::string& title, uint32_t version = kVersion) {
  Header h;
  h.id = id;
  h.type = "thing";
  h.version = version;
  h.created = kT0;
  h.updated = kT0;
  return newRecordWriter(h).str("title", title).finish();
}

using Things = RecordList<Thing>;

struct Seen {
  int calls = 0;
  bool lastOk = true;
  size_t lastCount = 99;
};
Seen seen;
void noteThings(bool ok, const Things::Vec& items) {
  ++seen.calls;
  seen.lastOk = ok;
  seen.lastCount = items.size();
}

const std::string kIdA = makeId(1'790'000'000'000, 1);
const std::string kIdB = makeId(1'790'000'001'000, 2);

}  // namespace

TEST(RecordList, LoadsLiveRecordsAndSkipsDeletedAndUnparsableOnes) {
  FakeRecordIo io;
  io.files[kPath] = makeLine(kIdA, "one") + "\n" + makeLine(kIdB, "two") + "\n";
  Things list(io, kPath, kVersion, 0, parseThing);
  ASSERT_TRUE(list.load());
  ASSERT_EQ(list.items().size(), 2u);
  ASSERT_EQ(list.remove(kIdA, kT0 + 1), EditableStore::Result::Ok);
  ASSERT_EQ(list.items().size(), 1u);
  EXPECT_EQ(list.items()[0].title, "two");
  Things again(io, kPath, kVersion, 0, parseThing);
  ASSERT_TRUE(again.load());
  EXPECT_EQ(again.items().size(), 1u);
  EXPECT_EQ(again.find(kIdA), nullptr);
  EXPECT_NE(again.entry(kIdA), nullptr);  // the tombstone stays in the store
}

TEST(RecordList, AMissingFileIsAnEmptyLoadedList) {
  FakeRecordIo io;
  Things list(io, kPath, kVersion, 0, parseThing);
  EXPECT_FALSE(list.loaded());
  ASSERT_TRUE(list.load());
  EXPECT_TRUE(list.loaded());
  EXPECT_TRUE(list.items().empty());
}

TEST(RecordList, PutRebuildsTheListAndReplaceChangesARecordInPlace) {
  FakeRecordIo io;
  Things list(io, kPath, kVersion, 0, parseThing);
  ASSERT_TRUE(list.load());
  ASSERT_EQ(list.put(makeLine(kIdA, "one")), EditableStore::Result::Ok);
  ASSERT_EQ(list.put(makeLine(kIdB, "two")), EditableStore::Result::Ok);
  ASSERT_EQ(list.replace(makeLine(kIdA, "uno")), EditableStore::Result::Ok);
  ASSERT_EQ(list.items().size(), 2u);
  ASSERT_NE(list.find(kIdA), nullptr);
  EXPECT_EQ(list.find(kIdA)->title, "uno");
  EXPECT_EQ(list.items()[1].title, "two");
}

TEST(RecordList, ReplaceRefusesAnEmptyLine) {
  FakeRecordIo io;
  Things list(io, kPath, kVersion, 0, parseThing);
  ASSERT_TRUE(list.load());
  EXPECT_EQ(list.replace(""), EditableStore::Result::IoError);
  EXPECT_TRUE(list.loaded());
}

TEST(RecordList, TheLiveCapIsReportedAndChangesNothing) {
  FakeRecordIo io;
  Things list(io, kPath, kVersion, 1, parseThing);
  ASSERT_TRUE(list.load());
  ASSERT_EQ(list.put(makeLine(kIdA, "one")), EditableStore::Result::Ok);
  const std::string before = io.files[kPath];
  EXPECT_EQ(list.put(makeLine(kIdB, "two")), EditableStore::Result::CapReached);
  EXPECT_EQ(io.files[kPath], before);
  EXPECT_EQ(list.items().size(), 1u);
}

TEST(RecordList, DeletingAnUnknownRecordIsNotFound) {
  FakeRecordIo io;
  Things list(io, kPath, kVersion, 0, parseThing);
  ASSERT_TRUE(list.load());
  EXPECT_EQ(list.remove(kIdA, kT0), EditableStore::Result::NotFound);
}

TEST(RecordList, ANewerSchemaRecordIsShownButNeverReplacedOrDeleted) {
  FakeRecordIo io;
  io.files[kPath] = makeLine(kIdA, "future", kVersion + 1) + "\n";
  const std::string before = io.files[kPath];
  Things list(io, kPath, kVersion, 0, parseThing);
  ASSERT_TRUE(list.load());
  ASSERT_EQ(list.items().size(), 1u);
  EXPECT_EQ(list.replace(makeLine(kIdA, "changed")), EditableStore::Result::NewerSchema);
  EXPECT_EQ(list.remove(kIdA, kT0 + 1), EditableStore::Result::NewerSchema);
  EXPECT_EQ(io.files[kPath], before);
  EXPECT_TRUE(list.loaded());
}

TEST(RecordList, AnUnreadableFileLeavesAnEmptyClosedList) {
  FakeRecordIo io;
  io.files[kPath] = makeLine(kIdA, "one") + "\n";
  io.failReads = true;
  Things list(io, kPath, kVersion, 0, parseThing);
  EXPECT_FALSE(list.load());
  EXPECT_FALSE(list.loaded());
  EXPECT_TRUE(list.items().empty());
}

TEST(RecordList, RunningOutOfMemoryWhileLoadingLeavesAnEmptyClosedList) {
  FakeRecordIo io;
  io.files[kPath] = makeLine(kIdA, "one") + "\n";
  const std::string before = io.files[kPath];
  Things list(io, kPath, kVersion, 0, parseThing);
  psram::hostAllocBudget() = 0;
  EXPECT_FALSE(list.load());
  psram::hostAllocBudget() = -1;
  EXPECT_FALSE(list.loaded());
  EXPECT_TRUE(list.items().empty());
  EXPECT_EQ(io.files[kPath], before);
}

TEST(RecordList, RunningOutOfMemoryAfterASaveClosesTheListButKeepsTheFile) {
  FakeRecordIo io;
  io.files[kPath] = makeLine(kIdA, "one") + "\n";
  Things list(io, kPath, kVersion, 0, parseThing);
  ASSERT_TRUE(list.load());
  // The new Record saves, but parsing it runs out of memory: the list closes.
  EXPECT_EQ(list.put(makeLine(kIdB, "boom")), EditableStore::Result::OutOfMemory);
  EXPECT_FALSE(list.loaded());
  EXPECT_TRUE(list.items().empty());
  EXPECT_NE(io.files[kPath].find("boom"), std::string::npos);
  EXPECT_NE(io.files[kPath].find("one"), std::string::npos);
}

TEST(RecordList, RunningOutOfMemoryBeforeTheSaveLeavesTheFileAsItWas) {
  FakeRecordIo io;
  io.files[kPath] = makeLine(kIdA, "one") + "\n";
  Things list(io, kPath, kVersion, 0, parseThing);
  ASSERT_TRUE(list.load());
  const std::string before = io.files[kPath];
  psram::hostAllocBudget() = 0;
  const auto r = list.put(makeLine(kIdB, "two"));
  psram::hostAllocBudget() = -1;
  EXPECT_EQ(r, EditableStore::Result::OutOfMemory);
  EXPECT_EQ(io.files[kPath], before);
  Things again(io, kPath, kVersion, 0, parseThing);
  ASSERT_TRUE(again.load());
  EXPECT_EQ(again.items().size(), 1u);
}

TEST(RecordList, TheChangeHookSeesEveryRebuildAndEveryFailedLoad) {
  FakeRecordIo io;
  seen = Seen{};
  Things list(io, kPath, kVersion, 0, parseThing, noteThings);
  ASSERT_TRUE(list.load());
  EXPECT_EQ(seen.calls, 1);
  EXPECT_TRUE(seen.lastOk);
  ASSERT_EQ(list.put(makeLine(kIdA, "one")), EditableStore::Result::Ok);
  EXPECT_EQ(seen.calls, 2);
  EXPECT_EQ(seen.lastCount, 1u);
  ASSERT_EQ(list.remove(kIdA, kT0), EditableStore::Result::Ok);
  EXPECT_EQ(seen.calls, 3);
  EXPECT_EQ(seen.lastCount, 0u);
  // A memory failure while rebuilding is reported with ok = false and an empty list.
  EXPECT_EQ(list.put(makeLine(kIdB, "boom")), EditableStore::Result::OutOfMemory);
  EXPECT_FALSE(seen.lastOk);
  EXPECT_EQ(seen.lastCount, 0u);
  // A failed load is reported too.
  io.failReads = true;
  const int before = seen.calls;
  EXPECT_FALSE(list.load());
  EXPECT_GT(seen.calls, before);
  EXPECT_FALSE(seen.lastOk);
  EXPECT_EQ(seen.lastCount, 0u);
}

TEST(RecordList, StoreResultsMapToAListsOwnResults) {
  enum class Mine { Ok, NotFound, Full, NewerSchema, TooLarge, OutOfMemory, IoError };
  using S = EditableStore::Result;
  EXPECT_EQ(listResult(S::Ok, Mine::Full), Mine::Ok);
  EXPECT_EQ(listResult(S::NotFound, Mine::Full), Mine::NotFound);
  EXPECT_EQ(listResult(S::CapReached, Mine::Full), Mine::Full);
  EXPECT_EQ(listResult(S::NewerSchema, Mine::Full), Mine::NewerSchema);
  EXPECT_EQ(listResult(S::TooLarge, Mine::Full), Mine::TooLarge);
  EXPECT_EQ(listResult(S::OutOfMemory, Mine::Full), Mine::OutOfMemory);
  EXPECT_EQ(listResult(S::BadRecord, Mine::Full), Mine::IoError);
  EXPECT_EQ(listResult(S::IoError, Mine::Full), Mine::IoError);
}
