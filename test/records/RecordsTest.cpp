#include <gtest/gtest.h>

#include <set>

#include "EditableStore.h"
#include "FakeRecordIo.h"
#include "MonthlyLog.h"
#include "Record.h"
#include "RecordId.h"

using namespace records;

namespace {

constexpr int64_t kT0 = 1'790'000'000;
constexpr char kPath[] = "/.flyleaf/tasks.jsonl";
constexpr char kDir[] = "/.flyleaf/reading";

std::string makeLine(const std::string& id, const std::string& title, int64_t updated = kT0, uint32_t version = 1) {
  Header h;
  h.id = id;
  h.type = "task";
  h.version = version;
  h.created = kT0;
  h.updated = updated;
  return newRecordWriter(h).str("title", title).finish();
}

// Makes PSRAM allocations fail after `ok` more succeed; restores on scope exit.
struct PsramBudget {
  explicit PsramBudget(long ok) { psram::hostAllocBudget() = ok; }
  ~PsramBudget() { psram::hostAllocBudget() = -1; }
};

const std::string kIdA = makeId(1'790'000'000'000, 1);
const std::string kIdB = makeId(1'790'000'001'000, 2);
const std::string kIdC = makeId(1'790'000'002'000, 3);

// --- JSON lines ---

TEST(JsonLine, WritesAndReadsBackEscapedStrings) {
  const std::string text = "a\"b\\c\nd\te\x01 \xC3\xA9";
  const std::string line = LineWriter().str("s", text).num("n", -5).boolean("b", true).finish();
  std::string s;
  int64_t n = 0;
  bool b = false;
  ASSERT_TRUE(fieldString(line, "s", s));
  EXPECT_EQ(s, text);
  ASSERT_TRUE(fieldInt(line, "n", n));
  EXPECT_EQ(n, -5);
  ASSERT_TRUE(fieldBool(line, "b", b));
  EXPECT_TRUE(b);
  EXPECT_EQ(line.find('\n'), std::string::npos);
}

TEST(JsonLine, DecodesUnicodeEscapes) {
  std::string s;
  ASSERT_TRUE(fieldString("{\"s\":\"\\u00e9\\ud83d\\ude00\"}", "s", s));
  EXPECT_EQ(s, "\xC3\xA9\xF0\x9F\x98\x80");
}

TEST(JsonLine, OnlyTopLevelMembersAreRead) {
  const std::string line = "{\"a\":{\"b\":1,\"x\":\"}\"},\"b\":2,\"l\":[1,{\"b\":3}]}";
  int64_t b = 0;
  ASSERT_TRUE(fieldInt(line, "b", b));
  EXPECT_EQ(b, 2);
}

TEST(JsonLine, RejectsTornAndMalformedLines) {
  EXPECT_FALSE(isCompleteObject("{\"a\":1"));
  EXPECT_FALSE(isCompleteObject("{\"a\":\"unterminated}"));
  EXPECT_FALSE(isCompleteObject("{\"a\":1}}"));
  EXPECT_FALSE(isCompleteObject("[1]"));
  EXPECT_FALSE(isCompleteObject(""));
  EXPECT_TRUE(isCompleteObject("{}"));
}

TEST(JsonLine, MemberNamesMatchByDecodedText) {
  const std::string line = "{\"\\u0075\":5,\"title\":\"x\"}";
  int64_t v = 0;
  ASSERT_TRUE(fieldInt(line, "u", v));
  EXPECT_EQ(v, 5);
  EXPECT_EQ(setFields(line, {{"u", "7"}}), "{\"\\u0075\":7,\"title\":\"x\"}");
}

TEST(JsonLine, RejectsBadScalarsAndMismatchedBrackets) {
  EXPECT_FALSE(isCompleteObject("{\"a\":wat}"));
  EXPECT_FALSE(isCompleteObject("{\"a\":[1,2}}"));
  EXPECT_FALSE(isCompleteObject("{\"a\":{\"b\":1]}"));
  EXPECT_TRUE(isCompleteObject("{\"a\":[1,{\"b\":null}],\"c\":-1.5e3,\"d\":true}"));
}

TEST(JsonLine, OutOfRangeIntegersAreRejected) {
  int64_t v = 0;
  EXPECT_FALSE(fieldInt("{\"n\":9223372036854775808}", "n", v));
  EXPECT_TRUE(fieldInt("{\"n\":9223372036854775807}", "n", v));
}

TEST(JsonLine, SetFieldsKeepsUnknownMembersByteForByte) {
  const std::string line = "{\"a\":1,\"future\":{\"x\": [1, 2]},\"b\":\"y\"}";
  EXPECT_EQ(setFields(line, {{"a", "9"}, {"z", "true"}}),
            "{\"a\":9,\"future\":{\"x\": [1, 2]},\"b\":\"y\",\"z\":true}");
  EXPECT_EQ(setFields("{\"a\":", {{"a", "1"}}), "");
}

TEST(JsonLine, TruncatesOnUtf8Boundary) {
  EXPECT_EQ(truncateUtf8("ab\xC3\xA9", 3), "ab");
  EXPECT_EQ(truncateUtf8("ab\xC3\xA9", 4), "ab\xC3\xA9");
  EXPECT_EQ(truncateUtf8("abc", 2), "ab");
}

// --- IDs ---

TEST(RecordId, HasFixedLengthAndIsValid) {
  const std::string id = makeId(1'790'000'000'000, 0x3FFFFFFF);
  EXPECT_EQ(id.size(), 16u);
  EXPECT_TRUE(isValidId(id));
  EXPECT_FALSE(isValidId("short"));
  EXPECT_FALSE(isValidId("0123456789ABCDEI"));  // I is not in the alphabet
  EXPECT_FALSE(isValidId("0123456789abcdef"));
}

TEST(RecordId, SortsByCreationTime) {
  std::string previous;
  for (int64_t ms = 1'790'000'000'000; ms < 1'790'000'000'000 + 100'000'000; ms += 7'777'777) {
    const std::string id = makeId(ms, static_cast<uint32_t>(ms * 2654435761u));
    EXPECT_LT(previous, id);
    previous = id;
  }
}

TEST(RecordId, DiffersByRandomBitsWithinOneMillisecond) {
  std::set<std::string> seen;
  for (uint32_t r = 0; r < 1000; r++) seen.insert(makeId(1'790'000'000'000, r * 1009));
  EXPECT_EQ(seen.size(), 1000u);
}

// --- Envelope and clock ---

TEST(Record, HeaderRoundTrips) {
  Header h;
  h.id = kIdA;
  h.type = "habit";
  h.version = 2;
  h.created = kT0;
  h.updated = kT0 + 5;
  h.deleted = kT0 + 9;
  const std::string line = newRecordWriter(h).str("title", "Read").finish();
  Header back;
  ASSERT_TRUE(parseHeader(line, back));
  EXPECT_EQ(back.id, kIdA);
  EXPECT_EQ(back.type, "habit");
  EXPECT_EQ(back.version, 2u);
  EXPECT_EQ(back.created, kT0);
  EXPECT_EQ(back.updated, kT0 + 5);
  EXPECT_TRUE(back.isDeleted());
  EXPECT_EQ(back.deleted, kT0 + 9);
}

TEST(Record, RejectsIncompleteEnvelopes) {
  Header h;
  EXPECT_FALSE(parseHeader("{\"id\":\"BAD\",\"t\":\"task\",\"v\":1,\"c\":1,\"u\":1}", h));
  EXPECT_FALSE(parseHeader("{\"id\":\"" + kIdA + "\",\"t\":\"task\",\"c\":1,\"u\":1}", h));
  EXPECT_FALSE(parseHeader("{\"id\":\"" + kIdA + "\",\"t\":\"task\",\"v\":0,\"c\":1,\"u\":1}", h));
}

TEST(Clock, UnsetBeforeYear2026) {
  EXPECT_FALSE(clockIsSane(0));
  EXPECT_FALSE(clockIsSane(1'767'225'599));  // 2025-12-31 23:59:59 UTC
  EXPECT_TRUE(clockIsSane(1'767'225'600));   // 2026-01-01 00:00:00 UTC
  EXPECT_TRUE(clockIsSane(kT0));
}

TEST(Clock, UtcYearMonth) {
  int y = 0, m = 0;
  utcYearMonth(1'767'225'600, y, m);
  EXPECT_EQ(y, 2026);
  EXPECT_EQ(m, 1);
  utcYearMonth(1'767'225'599, y, m);
  EXPECT_EQ(y, 2025);
  EXPECT_EQ(m, 12);
  utcYearMonth(1'785'000'000, y, m);  // 2026-07-25
  EXPECT_EQ(y, 2026);
  EXPECT_EQ(m, 7);
  utcYearMonth(0, y, m);
  EXPECT_EQ(y, 1970);
  EXPECT_EQ(m, 1);
}

// --- EditableStore ---

TEST(EditableStore, WritesAndReadsBack) {
  FakeRecordIo io;
  EditableStore a(io, kPath, 1);
  ASSERT_TRUE(a.load());
  EXPECT_EQ(a.put(makeLine(kIdA, "Buy milk")), EditableStore::Result::Ok);
  EXPECT_EQ(a.put(makeLine(kIdB, "Call \"Sam\"")), EditableStore::Result::Ok);
  EXPECT_TRUE(io.dirs.count("/.flyleaf"));
  EXPECT_EQ(io.files.count(std::string(kPath) + ".tmp"), 0u);

  EditableStore b(io, kPath, 1);
  ASSERT_TRUE(b.load());
  ASSERT_EQ(b.entries().size(), 2u);
  std::string title;
  ASSERT_TRUE(fieldString(b.find(kIdB)->line, "title", title));
  EXPECT_EQ(title, "Call \"Sam\"");
}

TEST(EditableStore, PutReplacesTheSameId) {
  FakeRecordIo io;
  EditableStore s(io, kPath, 1);
  ASSERT_TRUE(s.load());
  s.put(makeLine(kIdA, "one"));
  s.put(makeLine(kIdA, "two", kT0 + 1));
  ASSERT_EQ(s.entries().size(), 1u);
  std::string title;
  fieldString(s.find(kIdA)->line, "title", title);
  EXPECT_EQ(title, "two");
}

TEST(EditableStore, PutAllSavesTheBatchInOneWrite) {
  FakeRecordIo io;
  EditableStore s(io, kPath, 1);
  ASSERT_TRUE(s.load());
  ASSERT_EQ(s.put(makeLine(kIdA, "one")), EditableStore::Result::Ok);
  const size_t renames = io.renameCalls;
  EXPECT_EQ(s.putAll({makeLine(kIdA, "uno", kT0 + 1), makeLine(kIdB, "two"), makeLine(kIdC, "three")}),
            EditableStore::Result::Ok);
  EXPECT_EQ(io.renameCalls, renames + 1);
  EditableStore b(io, kPath, 1);
  ASSERT_TRUE(b.load());
  ASSERT_EQ(b.entries().size(), 3u);
  std::string title;
  ASSERT_TRUE(fieldString(b.find(kIdA)->line, "title", title));
  EXPECT_EQ(title, "uno");
  EXPECT_NE(b.find(kIdC), nullptr);
}

TEST(EditableStore, PutAllOfNothingIsOkAndWritesNothing) {
  FakeRecordIo io;
  EditableStore s(io, kPath, 1);
  ASSERT_TRUE(s.load());
  EXPECT_EQ(s.putAll({}), EditableStore::Result::Ok);
  EXPECT_EQ(io.files.count(kPath), 0u);
}

TEST(EditableStore, AFailedBatchSaveChangesNothing) {
  FakeRecordIo io;
  EditableStore s(io, kPath, 1);
  ASSERT_TRUE(s.load());
  ASSERT_EQ(s.put(makeLine(kIdA, "keep me")), EditableStore::Result::Ok);
  const std::string before = io.files[kPath];

  io.partialWriteBytes = 20;
  EXPECT_EQ(s.putAll({makeLine(kIdA, "edited", kT0 + 1), makeLine(kIdB, "new")}), EditableStore::Result::IoError);
  io.partialWriteBytes = -1;
  io.failRename = true;
  EXPECT_EQ(s.putAll({makeLine(kIdA, "edited", kT0 + 1), makeLine(kIdB, "new")}), EditableStore::Result::IoError);
  io.failRename = false;

  EXPECT_EQ(io.files[kPath], before);
  ASSERT_EQ(s.entries().size(), 1u);
  std::string title;
  fieldString(s.find(kIdA)->line, "title", title);
  EXPECT_EQ(title, "keep me");
  EditableStore reloaded(io, kPath, 1);
  ASSERT_TRUE(reloaded.load());
  EXPECT_EQ(reloaded.entries().size(), 1u);
}

TEST(EditableStore, ABatchPastTheCapChangesNothing) {
  FakeRecordIo io;
  EditableStore s(io, kPath, 1, 2);
  ASSERT_TRUE(s.load());
  ASSERT_EQ(s.put(makeLine(kIdA, "one")), EditableStore::Result::Ok);
  const std::string before = io.files[kPath];
  EXPECT_EQ(s.putAll({makeLine(kIdA, "uno", kT0 + 1), makeLine(kIdB, "two"), makeLine(kIdC, "three")}),
            EditableStore::Result::CapReached);
  EXPECT_EQ(io.files[kPath], before);
  ASSERT_EQ(s.entries().size(), 1u);
  std::string title;
  fieldString(s.find(kIdA)->line, "title", title);
  EXPECT_EQ(title, "one");
  // Exactly at the cap is fine.
  EXPECT_EQ(s.putAll({makeLine(kIdA, "uno", kT0 + 1), makeLine(kIdB, "two")}), EditableStore::Result::Ok);
}

TEST(EditableStore, ABatchNeverReplacesARecordFromNewerFirmware) {
  FakeRecordIo io;
  io.files[kPath] = makeLine(kIdA, "future", kT0, 2) + "\n";
  EditableStore s(io, kPath, 1);
  ASSERT_TRUE(s.load());
  const std::string before = io.files[kPath];
  EXPECT_EQ(s.putAll({makeLine(kIdB, "new"), makeLine(kIdA, "mine", kT0 + 1)}), EditableStore::Result::NewerSchema);
  EXPECT_EQ(io.files[kPath], before);
  EXPECT_EQ(s.find(kIdB), nullptr);
  EXPECT_EQ(s.entries().size(), 1u);
}

TEST(EditableStore, MissingFileIsEmpty) {
  FakeRecordIo io;
  EditableStore s(io, kPath, 1);
  EXPECT_TRUE(s.load());
  EXPECT_TRUE(s.entries().empty());
  io.failReads = true;
  EXPECT_FALSE(s.load());
}

TEST(EditableStore, PowerCutWhileWritingKeepsThePreviousVersion) {
  FakeRecordIo io;
  EditableStore s(io, kPath, 1);
  ASSERT_TRUE(s.load());
  ASSERT_EQ(s.put(makeLine(kIdA, "keep me")), EditableStore::Result::Ok);
  const std::string before = io.files[kPath];

  io.partialWriteBytes = 20;  // temp file torn mid-write
  EXPECT_EQ(s.put(makeLine(kIdA, "edited")), EditableStore::Result::IoError);
  EXPECT_EQ(io.files[kPath], before);

  io.failRename = true;  // cut between write and rename
  EXPECT_EQ(s.put(makeLine(kIdB, "new")), EditableStore::Result::IoError);
  EXPECT_EQ(io.files[kPath], before);

  // The failed edits are not visible in memory either.
  std::string title;
  fieldString(s.find(kIdA)->line, "title", title);
  EXPECT_EQ(title, "keep me");
  EXPECT_EQ(s.find(kIdB), nullptr);

  EditableStore reloaded(io, kPath, 1);
  ASSERT_TRUE(reloaded.load());
  EXPECT_EQ(reloaded.entries().size(), 1u);
}

TEST(EditableStore, CutAfterTheOldFileIsRemovedRecoversTheTempFile) {
  FakeRecordIo io;
  EditableStore s(io, kPath, 1);
  ASSERT_TRUE(s.load());
  ASSERT_EQ(s.put(makeLine(kIdA, "keep me")), EditableStore::Result::Ok);

  io.failRenameAfterRemove = true;  // replaceFile removed the file, then the rename failed
  // The complete temp file now holds the save and load() adopts it, so the save is reported (no retry duplicate).
  EXPECT_EQ(s.put(makeLine(kIdB, "new")), EditableStore::Result::Ok);
  EXPECT_NE(s.find(kIdB), nullptr);
  EXPECT_EQ(io.files.count(kPath), 0u);
  io.failRenameAfterRemove = false;

  EditableStore reloaded(io, kPath, 1);
  ASSERT_TRUE(reloaded.load());
  EXPECT_EQ(reloaded.entries().size(), 2u);
  EXPECT_NE(reloaded.find(kIdA), nullptr);
  EXPECT_NE(reloaded.find(kIdB), nullptr);
  EXPECT_EQ(io.files.count(kPath), 1u);  // the temp file took the file's place
  EXPECT_EQ(io.files.count(std::string(kPath) + ".tmp"), 0u);
}

TEST(EditableStore, TornTempFileIsNotAdoptedWhenTheFileIsMissing) {
  FakeRecordIo io;
  io.files[std::string(kPath) + ".tmp"] = makeLine(kIdA, "ok") + "\n{\"id\":\"torn";
  EditableStore s(io, kPath, 1);
  ASSERT_TRUE(s.load());
  EXPECT_TRUE(s.entries().empty());
}

TEST(EditableStore, ARecoveryThatCannotBePromotedRefusesEditsAndKeepsTheTempFile) {
  FakeRecordIo io;
  const std::string tmp = std::string(kPath) + ".tmp";
  const std::string saved = makeLine(kIdA, "saved") + "\n";
  io.files[tmp] = saved;
  io.failRename = true;
  EditableStore s(io, kPath, 1);
  ASSERT_TRUE(s.load());
  ASSERT_NE(s.find(kIdA), nullptr);
  EXPECT_EQ(s.put(makeLine(kIdB, "new")), EditableStore::Result::IoError);
  EXPECT_EQ(io.files[tmp], saved);  // the only copy was not written over
  EXPECT_EQ(s.find(kIdB), nullptr);

  io.failRename = false;
  EXPECT_EQ(s.put(makeLine(kIdB, "new")), EditableStore::Result::Ok);
  EditableStore reloaded(io, kPath, 1);
  ASSERT_TRUE(reloaded.load());
  EXPECT_EQ(reloaded.entries().size(), 2u);
}

TEST(EditableStore, AnUncheckableFailedRenameRefusesSavesUntilTheFileCanBeChecked) {
  FakeRecordIo io;
  const std::string tmp = std::string(kPath) + ".tmp";
  EditableStore s(io, kPath, 1);
  ASSERT_TRUE(s.load());
  ASSERT_EQ(s.put(makeLine(kIdA, "keep me")), EditableStore::Result::Ok);

  io.failRenameAfterRemove = true;  // the old file is removed, the rename fails...
  io.failFileSize = true;           // ...and the main file cannot be checked
  EXPECT_EQ(s.put(makeLine(kIdB, "new")), EditableStore::Result::IoError);
  EXPECT_EQ(s.find(kIdB), nullptr);
  const std::string onlyCopy = io.files[tmp];
  io.failRenameAfterRemove = false;

  io.partialWriteBytes = 5;  // a later save that would be cut must not touch the only copy
  EXPECT_EQ(s.put(makeLine(kIdC, "later")), EditableStore::Result::IoError);
  EXPECT_EQ(io.files[tmp], onlyCopy);
  io.partialWriteBytes = -1;

  EditableStore restarted(io, kPath, 1);  // a restart loses nothing
  ASSERT_TRUE(restarted.load());
  EXPECT_NE(restarted.find(kIdA), nullptr);
  // Known limit: the refused save is part of the only complete copy (two renames and the size check all
  // failed), so it comes back too. Dropping it would mean dropping kIdA with it.
  EXPECT_NE(restarted.find(kIdB), nullptr);

  io.failFileSize = false;  // checkable again: the temp file is promoted, then the save goes through
  EXPECT_EQ(s.put(makeLine(kIdC, "later")), EditableStore::Result::Ok);
  EditableStore reloaded(io, kPath, 1);
  ASSERT_TRUE(reloaded.load());
  EXPECT_NE(reloaded.find(kIdA), nullptr);
  EXPECT_NE(reloaded.find(kIdC), nullptr);
  EXPECT_EQ(io.files.count(tmp), 0u);
}

TEST(EditableStore, AnUncheckableFailedRenameIsSettledByASecondRename) {
  FakeRecordIo io;
  EditableStore s(io, kPath, 1);
  ASSERT_TRUE(s.load());
  ASSERT_EQ(s.put(makeLine(kIdA, "keep me")), EditableStore::Result::Ok);

  io.renameFailuresLeft = 1;  // the old file is removed and the rename fails once
  io.failFileSize = true;     // the main file cannot be checked
  EXPECT_EQ(s.put(makeLine(kIdB, "new")), EditableStore::Result::Ok);  // the retry committed it
  EXPECT_NE(s.find(kIdB), nullptr);
  io.failFileSize = false;

  EditableStore restarted(io, kPath, 1);  // the result matches the card: no retry duplicate
  ASSERT_TRUE(restarted.load());
  EXPECT_NE(restarted.find(kIdA), nullptr);
  EXPECT_NE(restarted.find(kIdB), nullptr);
  EXPECT_EQ(io.files.count(std::string(kPath) + ".tmp"), 0u);
}

TEST(EditableStore, AnUncheckableFailedRenameWithTheOldFileIntactDropsTheTempFile) {
  FakeRecordIo io;
  const std::string tmp = std::string(kPath) + ".tmp";
  EditableStore s(io, kPath, 1);
  ASSERT_TRUE(s.load());
  ASSERT_EQ(s.put(makeLine(kIdA, "keep me")), EditableStore::Result::Ok);

  io.failRename = true;  // the old file stays, the rename fails, and the check fails too
  io.failFileSize = true;
  EXPECT_EQ(s.put(makeLine(kIdB, "new")), EditableStore::Result::IoError);
  io.failRename = false;
  io.failFileSize = false;

  // The next save sees the old file and drops the temp file holding the refused save: no duplicate appears.
  EXPECT_EQ(s.put(makeLine(kIdC, "later")), EditableStore::Result::Ok);
  EditableStore reloaded(io, kPath, 1);
  ASSERT_TRUE(reloaded.load());
  EXPECT_EQ(reloaded.find(kIdB), nullptr);
  EXPECT_NE(reloaded.find(kIdC), nullptr);
}

TEST(EditableStore, ARecoveryPromotedAndEditedByAnotherStoreIsNotOverwrittenByAStaleOne) {
  FakeRecordIo io;
  const std::string tmp = std::string(kPath) + ".tmp";
  io.files[tmp] = makeLine(kIdA, "saved") + "\n";
  io.failRename = true;
  EditableStore first(io, kPath, 1);  // its promotion fails: it must promote before its next save
  ASSERT_TRUE(first.load());
  io.failRename = false;

  EditableStore second(io, kPath, 1);  // e.g. the Habit linker loading the same file
  ASSERT_TRUE(second.load());          // promotes the temp file...
  ASSERT_EQ(io.files.count(tmp), 0u);
  ASSERT_EQ(second.put(makeLine(kIdA, "edited by the linker")), EditableStore::Result::Ok);  // ...and edits it
  const std::string afterSecond = io.files[kPath];

  // The first store's Records are stale: its save is refused, the main file is untouched, and so is every
  // later save until it reloads.
  EXPECT_EQ(first.put(makeLine(kIdB, "new")), EditableStore::Result::IoError);
  EXPECT_EQ(first.find(kIdB), nullptr);
  EXPECT_EQ(first.put(makeLine(kIdB, "new")), EditableStore::Result::IoError);
  EXPECT_EQ(io.files[kPath], afterSecond);

  ASSERT_TRUE(first.load());  // reload and retry
  EXPECT_EQ(first.put(makeLine(kIdB, "new")), EditableStore::Result::Ok);
  EditableStore reloaded(io, kPath, 1);
  ASSERT_TRUE(reloaded.load());
  std::string title;
  fieldString(reloaded.find(kIdA)->line, "title", title);
  EXPECT_EQ(title, "edited by the linker");
  EXPECT_NE(reloaded.find(kIdB), nullptr);
}

TEST(EditableStore, LeftoverTempFileFromACutDoesNotAffectLoading) {
  FakeRecordIo io;
  io.files[std::string(kPath) + ".tmp"] = "{\"id\":\"torn";
  io.files[kPath] = makeLine(kIdA, "ok") + "\n";
  EditableStore s(io, kPath, 1);
  ASSERT_TRUE(s.load());
  EXPECT_EQ(s.entries().size(), 1u);
}

TEST(EditableStore, NewerSchemaIsKeptAndNeverOverwritten) {
  FakeRecordIo io;
  const std::string future = makeLine(kIdA, "from the future", kT0, 2);
  io.files[kPath] = future + "\n";
  EditableStore s(io, kPath, 1);
  ASSERT_TRUE(s.load());
  ASSERT_EQ(s.entries().size(), 1u);  // readable
  EXPECT_EQ(s.put(makeLine(kIdA, "overwrite")), EditableStore::Result::NewerSchema);
  EXPECT_EQ(s.markDeleted(kIdA, kT0 + 1), EditableStore::Result::NewerSchema);
  EXPECT_EQ(s.put(makeLine(kIdB, "new", kT0, 2)), EditableStore::Result::BadRecord);
  EXPECT_EQ(io.files[kPath], future + "\n");
  // Adding other records rewrites the file but keeps the newer line verbatim.
  EXPECT_EQ(s.put(makeLine(kIdB, "mine")), EditableStore::Result::Ok);
  EXPECT_NE(io.files[kPath].find(future + "\n"), std::string::npos);
}

TEST(EditableStore, UnknownFieldsSurviveARewrite) {
  FakeRecordIo io;
  std::string line = makeLine(kIdA, "x");
  line.insert(line.size() - 1, ",\"later\":{\"k\": [1, 2]}");
  io.files[kPath] = line + "\n";
  EditableStore s(io, kPath, 1);
  ASSERT_TRUE(s.load());
  ASSERT_EQ(s.put(makeLine(kIdB, "other")), EditableStore::Result::Ok);
  EXPECT_NE(io.files[kPath].find("\"later\":{\"k\": [1, 2]}"), std::string::npos);
  ASSERT_EQ(s.markDeleted(kIdA, kT0 + 3), EditableStore::Result::Ok);
  EXPECT_NE(io.files[kPath].find("\"later\":{\"k\": [1, 2]}"), std::string::npos);
}

TEST(EditableStore, DeleteMarksTheRecordInsteadOfErasingIt) {
  FakeRecordIo io;
  EditableStore s(io, kPath, 1);
  ASSERT_TRUE(s.load());
  s.put(makeLine(kIdA, "gone"));
  ASSERT_EQ(s.markDeleted(kIdA, kT0 + 60), EditableStore::Result::Ok);
  EXPECT_EQ(s.markDeleted("0000000000000000", kT0), EditableStore::Result::NotFound);
  ASSERT_EQ(s.entries().size(), 1u);
  EXPECT_TRUE(s.find(kIdA)->header.isDeleted());
  EXPECT_EQ(s.find(kIdA)->header.deleted, kT0 + 60);
  EXPECT_EQ(s.find(kIdA)->header.updated, kT0 + 60);
  EXPECT_EQ(s.liveCount(), 0u);

  EditableStore again(io, kPath, 1);
  ASSERT_TRUE(again.load());
  EXPECT_TRUE(again.find(kIdA)->header.isDeleted());
}

TEST(EditableStore, CapRejectsNewRecordsButNotEditsOrDeletes) {
  FakeRecordIo io;
  EditableStore s(io, kPath, 1, 2);
  ASSERT_TRUE(s.load());
  const std::string ids[3] = {makeId(1'790'000'000'000, 1), makeId(1'790'000'000'001, 2), makeId(1'790'000'000'002, 3)};
  EXPECT_EQ(s.put(makeLine(ids[0], "a")), EditableStore::Result::Ok);
  EXPECT_EQ(s.put(makeLine(ids[1], "b")), EditableStore::Result::Ok);
  EXPECT_EQ(s.put(makeLine(ids[2], "c")), EditableStore::Result::CapReached);
  EXPECT_EQ(s.entries().size(), 2u);
  EXPECT_EQ(s.put(makeLine(ids[0], "a2", kT0 + 1)), EditableStore::Result::Ok);
  ASSERT_EQ(s.markDeleted(ids[0], kT0 + 2), EditableStore::Result::Ok);
  EXPECT_EQ(s.put(makeLine(ids[2], "c")), EditableStore::Result::Ok);  // a slot is free again
}

TEST(EditableStore, SkipsBadLinesAndCountsThem) {
  FakeRecordIo io;
  io.files[kPath] = makeLine(kIdA, "ok") + "\nnot json\n\n{\"id\":\"x\"}\n";
  EditableStore s(io, kPath, 1);
  ASSERT_TRUE(s.load());
  EXPECT_EQ(s.entries().size(), 1u);
  EXPECT_EQ(s.skippedLines(), 2u);
}

TEST(EditableStore, RejectsOversizedAndMultilineRecords) {
  FakeRecordIo io;
  EditableStore s(io, kPath, 1);
  ASSERT_TRUE(s.load());
  EXPECT_EQ(s.put(makeLine(kIdA, std::string(2000, 'x'))), EditableStore::Result::TooLarge);
  EXPECT_EQ(s.put(makeLine(kIdA, "x") + "\n" + makeLine(kIdB, "y")), EditableStore::Result::TooLarge);
  EXPECT_EQ(s.put("garbage"), EditableStore::Result::BadRecord);
}

// --- MonthlyLog ---

TEST(MonthlyLog, AppendsAndReadsBackInOrder) {
  FakeRecordIo io;
  MonthlyLog log(io, kDir, 1);
  EXPECT_EQ(log.pathFor(2026, 12), "/.flyleaf/reading/2026-12.jsonl");
  EXPECT_EQ(log.append(2026, 12, makeLine(kIdA, "one")), MonthlyLog::Result::Ok);
  EXPECT_EQ(log.append(2026, 12, makeLine(kIdB, "two")), MonthlyLog::Result::Ok);
  EXPECT_EQ(log.append(2027, 1, makeLine(kIdB, "next month")), MonthlyLog::Result::Ok);
  EXPECT_TRUE(io.dirs.count(kDir));

  LineList lines;
  ASSERT_TRUE(log.readMonth(2026, 12, lines));
  ASSERT_EQ(lines.size(), 2u);
  EXPECT_EQ(lines[0], makeLine(kIdA, "one"));
  ASSERT_TRUE(log.readMonth(2027, 1, lines));
  EXPECT_EQ(lines.size(), 1u);
  ASSERT_TRUE(log.readMonth(2020, 1, lines));
  EXPECT_TRUE(lines.empty());
}

TEST(MonthlyLog, ALogValidatedThisBootIsAppendedToWithoutExtraOpens) {
  FakeRecordIo io;
  MonthlyLog log(io, kDir, 1);
  ASSERT_EQ(log.append(2026, 12, makeLine(kIdA, "one")), MonthlyLog::Result::Ok);
  const int sizes = io.fileSizeCalls, tails = io.readTailCalls, dirs = io.ensureDirCalls;
  ASSERT_EQ(log.append(2026, 12, makeLine(kIdB, "two")), MonthlyLog::Result::Ok);
  EXPECT_EQ(io.fileSizeCalls, sizes + 1);  // one size lookup guards the cache against other writers
  EXPECT_EQ(io.readTailCalls, tails);
  EXPECT_EQ(io.ensureDirCalls, dirs);
  LineList lines;
  ASSERT_TRUE(log.readMonth(2026, 12, lines));
  EXPECT_EQ(lines.size(), 2u);
}

TEST(MonthlyLog, AnAppendByAnotherWriterSurvivesOurFailedAppend) {
  FakeRecordIo io;
  MonthlyLog ours(io, kDir, 1);
  MonthlyLog other(io, kDir, 1);
  ASSERT_EQ(ours.append(2026, 12, makeLine(kIdA, "one")), MonthlyLog::Result::Ok);
  ASSERT_EQ(other.append(2026, 12, makeLine(kIdB, "two")), MonthlyLog::Result::Ok);
  io.partialWriteBytes = 5;
  EXPECT_EQ(ours.append(2026, 12, makeLine(kIdA, "three")), MonthlyLog::Result::IoError);
  LineList lines;
  ASSERT_TRUE(ours.readMonth(2026, 12, lines));
  EXPECT_EQ(lines.size(), 2u);
}

TEST(MonthlyLog, RefusesALineThatWouldPushTheFilePastTheCap) {
  FakeRecordIo io;
  MonthlyLog log(io, kDir, 1);
  const std::string path = log.pathFor(2026, 12);
  io.files[path] = std::string(MonthlyLog::kMaxFileBytes - 10, '\n');
  EXPECT_EQ(log.append(2026, 12, makeLine(kIdA, "one")), MonthlyLog::Result::TooLarge);
  EXPECT_EQ(io.files[path].size(), MonthlyLog::kMaxFileBytes - 10);
}

TEST(MonthlyLog, AFailedAppendMakesTheNextOneCheckTheTailAgain) {
  FakeRecordIo io;
  MonthlyLog log(io, kDir, 1);
  ASSERT_EQ(log.append(2026, 12, makeLine(kIdA, "one")), MonthlyLog::Result::Ok);
  io.partialWriteBytes = 7;
  io.failTruncate = true;  // the rollback fails too, so a torn tail stays
  EXPECT_EQ(log.append(2026, 12, makeLine(kIdB, "two")), MonthlyLog::Result::IoError);
  io.failTruncate = false;
  EXPECT_EQ(log.append(2026, 12, makeLine(kIdB, "two")), MonthlyLog::Result::Ok);
  LineList lines;
  ASSERT_TRUE(log.readMonth(2026, 12, lines));
  EXPECT_EQ(lines.size(), 2u);
}

TEST(MonthlyLog, RoomForALineLeavesATornTailOut) {
  FakeRecordIo io;
  MonthlyLog log(io, kDir, 1);
  const std::string path = log.pathFor(2026, 12);
  // Complete lines up to 200 bytes below the cap, then a 150-byte torn tail that append() would trim.
  io.files[path] = std::string(MonthlyLog::kMaxFileBytes - 200, '\n') + std::string(150, 'x');
  EXPECT_EQ(log.hasRoomFor(2026, 12, 150), MonthlyLog::Result::Ok);
  EXPECT_EQ(log.hasRoomFor(2026, 12, 200), MonthlyLog::Result::TooLarge);  // a genuinely full month still refuses
}

TEST(MonthlyLog, IgnoresACutOffLastLineWhenReading) {
  FakeRecordIo io;
  MonthlyLog log(io, kDir, 1);
  const std::string path = log.pathFor(2026, 12);
  const std::string whole = makeLine(kIdA, "one");
  io.files[path] = whole + "\n" + makeLine(kIdB, "two").substr(0, 30);
  LineList lines;
  ASSERT_TRUE(log.readMonth(2026, 12, lines));
  ASSERT_EQ(lines.size(), 1u);
  EXPECT_EQ(lines[0], whole);
}

TEST(MonthlyLog, TrimsACutOffLastLineBeforeAppending) {
  FakeRecordIo io;
  MonthlyLog log(io, kDir, 1);
  const std::string path = log.pathFor(2026, 12);
  io.files[path] = makeLine(kIdA, "one") + "\n" + makeLine(kIdB, "two").substr(0, 30);
  ASSERT_EQ(log.append(2026, 12, makeLine(kIdB, "two")), MonthlyLog::Result::Ok);
  EXPECT_EQ(io.files[path], makeLine(kIdA, "one") + "\n" + makeLine(kIdB, "two") + "\n");
}

TEST(MonthlyLog, FailedAppendIsRolledBack) {
  FakeRecordIo io;
  MonthlyLog log(io, kDir, 1);
  const std::string path = log.pathFor(2026, 12);
  ASSERT_EQ(log.append(2026, 12, makeLine(kIdA, "one")), MonthlyLog::Result::Ok);
  const std::string before = io.files[path];
  io.partialWriteBytes = 25;
  EXPECT_EQ(log.append(2026, 12, makeLine(kIdB, "two")), MonthlyLog::Result::IoError);
  EXPECT_EQ(io.files[path], before);

  // A failed first write leaves no file behind.
  FakeRecordIo io2;
  MonthlyLog log2(io2, kDir, 1);
  io2.partialWriteBytes = 10;
  EXPECT_EQ(log2.append(2026, 12, makeLine(kIdA, "one")), MonthlyLog::Result::IoError);
  EXPECT_EQ(io2.files.count(log2.pathFor(2026, 12)), 0u);
}

TEST(MonthlyLog, AMonthThatCannotBeMeasuredIsLeftAlone) {
  FakeRecordIo io;
  MonthlyLog log(io, kDir, 1);
  const std::string path = log.pathFor(2026, 12);
  ASSERT_EQ(log.append(2026, 12, makeLine(kIdA, "one")), MonthlyLog::Result::Ok);
  const std::string before = io.files[path];
  io.failFileSize = true;  // exists, but opening it failed: not a new month
  io.partialWriteBytes = 5;
  EXPECT_EQ(log.append(2026, 12, makeLine(kIdB, "two")), MonthlyLog::Result::IoError);
  EXPECT_EQ(io.files[path], before);
}

TEST(MonthlyLog, NeverWritesNewerSchemaOrBadLines) {
  FakeRecordIo io;
  MonthlyLog log(io, kDir, 1);
  EXPECT_EQ(log.append(2026, 12, makeLine(kIdA, "x", kT0, 2)), MonthlyLog::Result::NewerSchema);
  EXPECT_EQ(log.append(2026, 12, "garbage"), MonthlyLog::Result::BadRecord);
  EXPECT_EQ(log.append(2026, 12, makeLine(kIdA, "x") + "\n"), MonthlyLog::Result::TooLarge);
  EXPECT_TRUE(io.files.empty());
  // Existing newer lines are still readable.
  io.files[log.pathFor(2026, 12)] = makeLine(kIdA, "future", kT0, 2) + "\n";
  LineList lines;
  ASSERT_TRUE(log.readMonth(2026, 12, lines));
  EXPECT_EQ(lines.size(), 1u);
}

TEST(MonthlyLog, NewestLineForAnIdWinsAndDeletesDrop) {
  FakeRecordIo io;
  MonthlyLog log(io, kDir, 1);
  log.append(2026, 12, makeLine(kIdA, "first"));
  log.append(2026, 12, makeLine(kIdB, "other"));
  log.append(2026, 12, makeLine(kIdA, "second", kT0 + 1));
  log.append(2026, 12, withDeleted(makeLine(kIdB, "other"), kT0 + 2));
  LineList lines;
  ASSERT_TRUE(log.readMonth(2026, 12, lines));
  ASSERT_EQ(lines.size(), 4u);
  auto live = MonthlyLog::latestPerId(lines);
  ASSERT_EQ(live.size(), 1u);
  std::string title;
  fieldString(live[0], "title", title);
  EXPECT_EQ(title, "second");
  EXPECT_EQ(MonthlyLog::latestPerId(lines, true).size(), 2u);
}

// --- Out of PSRAM ---

TEST(RecordsOutOfMemory, PutReportsOutOfMemoryAndKeepsTheStore) {
  FakeRecordIo io;
  EditableStore s(io, kPath, 1);
  ASSERT_TRUE(s.load());
  ASSERT_EQ(s.put(makeLine(kIdA, "one")), EditableStore::Result::Ok);
  const std::string before = io.files[kPath];
  {
    PsramBudget none(0);
    EXPECT_EQ(s.put(makeLine(kIdB, std::string(200, 'x'))), EditableStore::Result::OutOfMemory);
    EXPECT_EQ(s.put(makeLine(kIdA, std::string(200, 'y'))), EditableStore::Result::OutOfMemory);
  }
  EXPECT_EQ(s.entries().size(), 1u);
  EXPECT_EQ(io.files[kPath], before);
  EXPECT_EQ(s.put(makeLine(kIdB, "two")), EditableStore::Result::Ok);
}

TEST(RecordsOutOfMemory, PutFailingWhileSavingRollsBack) {
  FakeRecordIo io;
  EditableStore s(io, kPath, 1);
  ASSERT_TRUE(s.load());
  // Room for the entry list and the line, not for the file buffer.
  PsramBudget some(2);
  EXPECT_EQ(s.put(makeLine(kIdA, std::string(200, 'x'))), EditableStore::Result::OutOfMemory);
  EXPECT_TRUE(s.entries().empty());
  EXPECT_EQ(io.files.count(kPath), 0u);
}

TEST(RecordsOutOfMemory, LoadReportsOutOfMemory) {
  FakeRecordIo io;
  {
    EditableStore w(io, kPath, 1);
    ASSERT_TRUE(w.load());
    ASSERT_EQ(w.put(makeLine(kIdA, std::string(200, 'x'))), EditableStore::Result::Ok);
    ASSERT_EQ(w.put(makeLine(kIdB, std::string(200, 'y'))), EditableStore::Result::Ok);
  }
  for (long ok = 0; ok < 4; ok++) {
    EditableStore s(io, kPath, 1);
    bool loaded;
    {
      PsramBudget budget(ok);
      loaded = s.load();
    }
    EXPECT_FALSE(loaded) << "budget " << ok;
    EXPECT_TRUE(s.outOfMemory());
    EXPECT_TRUE(s.entries().empty());
  }
  EditableStore again(io, kPath, 1);
  EXPECT_TRUE(again.load());
  EXPECT_FALSE(again.outOfMemory());
  EXPECT_EQ(again.entries().size(), 2u);
}

TEST(RecordsOutOfMemory, MonthlyLogReadReportsOutOfMemory) {
  FakeRecordIo io;
  MonthlyLog log(io, kDir, 1);
  ASSERT_EQ(log.append(2026, 12, makeLine(kIdA, std::string(200, 'x'))), MonthlyLog::Result::Ok);
  ASSERT_EQ(log.append(2026, 12, makeLine(kIdB, std::string(200, 'y'))), MonthlyLog::Result::Ok);
  for (long ok = 0; ok < 4; ok++) {
    LineList lines;  // fresh each time: a reused list keeps its capacity
    bool read;
    {
      PsramBudget budget(ok);
      read = log.readMonth(2026, 12, lines);
    }
    EXPECT_FALSE(read) << "budget " << ok;
    EXPECT_TRUE(log.lastReadRanOutOfMemory());
    EXPECT_TRUE(lines.empty());
  }
  LineList lines;
  EXPECT_TRUE(log.readMonth(2026, 12, lines));
  EXPECT_FALSE(log.lastReadRanOutOfMemory());
  EXPECT_EQ(lines.size(), 2u);
}

TEST(RecordsOutOfMemory, AppendReportsOutOfMemoryReadingTheTail) {
  FakeRecordIo io;
  MonthlyLog log(io, kDir, 1);
  ASSERT_EQ(log.append(2026, 12, makeLine(kIdA, std::string(200, 'x'))), MonthlyLog::Result::Ok);
  const std::string before = io.files[log.pathFor(2026, 12)];
  MonthlyLog afterRestart(io, kDir, 1);  // a log not yet validated this boot reads the tail
  {
    PsramBudget none(0);
    EXPECT_EQ(afterRestart.append(2026, 12, makeLine(kIdB, "two")), MonthlyLog::Result::OutOfMemory);
  }
  EXPECT_EQ(io.files[log.pathFor(2026, 12)], before);
}

}  // namespace
