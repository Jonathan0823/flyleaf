#include <gtest/gtest.h>

#include "FakeRecordIo.h"
#include "FocusLog.h"

using namespace focuslog;
using R = FocusLog::Result;

namespace {
constexpr int64_t kNow = 1'790'000'000;  // 2026-09-21 UTC
constexpr uint32_t kWork = 25 * 60;
constexpr char kMonthFile[] = "/.flyleaf/focus/2026-09.jsonl";
}  // namespace

TEST(FocusLog, StartWithoutIntentIsRecordedAndOpen) {
  FakeRecordIo io;
  FocusLog log(io);
  std::string id;
  ASSERT_EQ(log.begin(kNow, 1, kWork, "", "", &id), R::Ok);
  Entry open;
  ASSERT_TRUE(log.findOpen(kNow + 5, open));
  EXPECT_EQ(open.id, id);
  EXPECT_EQ(open.start, kNow);
  EXPECT_EQ(open.plannedSeconds, kWork);
  EXPECT_TRUE(open.intent.empty());
  EXPECT_TRUE(open.taskId.empty());
  EXPECT_TRUE(open.isRunning());
}

TEST(FocusLog, IntentAndOutcomeSurviveARestart) {
  FakeRecordIo io;
  std::string id;
  {
    FocusLog log(io);
    ASSERT_EQ(log.begin(kNow, 1, kWork, "Write chapter \"2\"", "TASKID0000000001", &id), R::Ok);
    ASSERT_EQ(log.end(kNow + kWork, kNow + kWork, true), R::Ok);
  }
  {
    FocusLog restarted(io);  // the outcome prompt is still waiting
    Entry open;
    ASSERT_TRUE(restarted.findOpen(kNow + kWork + 600, open));
    EXPECT_FALSE(open.isRunning());
    EXPECT_EQ(open.end, kNow + kWork);
    EXPECT_TRUE(open.completed);
    EXPECT_EQ(restarted.answer(kNow + kWork + 600, Outcome::Partly), R::Ok);
  }
  FocusLog again(io);
  Entry open;
  EXPECT_FALSE(again.findOpen(kNow + kWork + 900, open));
  records::LineList lines;
  ASSERT_TRUE(records::MonthlyLog(io, kDir, 1).readMonth(2026, 9, lines));
  const auto latest = records::MonthlyLog::latestPerId(lines);
  ASSERT_EQ(latest.size(), 1u);
  Entry e;
  ASSERT_TRUE(parseEntry(std::string_view(latest[0].data(), latest[0].size()), e));
  EXPECT_EQ(e.id, id);
  EXPECT_EQ(e.intent, "Write chapter \"2\"");
  EXPECT_EQ(e.taskId, "TASKID0000000001");
  EXPECT_EQ(e.outcome, Outcome::Partly);
  EXPECT_TRUE(e.completed);
  EXPECT_FALSE(e.isOpen());
}

TEST(FocusLog, TheOpenSessionStaysInRamSoEndingAndAnsweringReadNoFile) {
  FakeRecordIo io;
  FocusLog log(io);
  ASSERT_EQ(log.begin(kNow, 1, kWork, "write", "TASKID0000000001"), R::Ok);
  io.failReads = true;  // any month-file read would now fail
  ASSERT_EQ(log.end(kNow + kWork, kNow + kWork, true), R::Ok);
  ASSERT_EQ(log.answer(kNow + kWork + 5, Outcome::Done), R::Ok);
  EXPECT_EQ(log.closeUnanswered(kNow + kWork + 9), R::NothingOpen);
  io.failReads = false;
  Entry open;
  EXPECT_FALSE(log.findOpen(kNow + kWork + 10, open));
  Totals t;
  ASSERT_TRUE(log.totalsBetween(kNow - 10, kNow + 10000, t));
  EXPECT_EQ(t.completed, 1u);
  EXPECT_EQ(t.done, 1u);
}

TEST(FocusLog, AFailedWriteMakesTheNextCallReadTheFileAgain) {
  FakeRecordIo io;
  FocusLog log(io);
  ASSERT_EQ(log.begin(kNow, 1, kWork, "", ""), R::Ok);
  io.partialWriteBytes = 10;
  EXPECT_NE(log.end(kNow + 60, kNow + 60, false), R::Ok);
  EXPECT_EQ(log.end(kNow + 61, kNow + 61, false), R::Ok);  // read back from the repaired file
  Entry open;
  ASSERT_TRUE(log.findOpen(kNow + 70, open));
  EXPECT_EQ(open.end, kNow + 61);
}

TEST(FocusLog, AFailedMonthReadIsNotNothingOpen) {
  FakeRecordIo io;
  {
    FocusLog first(io);
    ASSERT_EQ(first.begin(kNow, 1, kWork, "", ""), R::Ok);
  }
  FocusLog restarted(io);  // knows nothing about the open Session: it must read the file
  io.failReads = true;
  EXPECT_EQ(restarted.closeUnanswered(kNow + 60), R::IoError);
  EXPECT_EQ(restarted.begin(kNow + 61, 2, kWork, "", ""), R::IoError);  // no second Session beside a stale one
  io.failReads = false;
  EXPECT_EQ(restarted.closeUnanswered(kNow + 62), R::Ok);
}

TEST(FocusLog, StopClosesWithoutAnAnswer) {
  FakeRecordIo io;
  FocusLog log(io);
  ASSERT_EQ(log.begin(kNow, 1, kWork, "x", ""), R::Ok);
  ASSERT_EQ(log.closeUnanswered(kNow + 120), R::Ok);
  Entry open;
  EXPECT_FALSE(log.findOpen(kNow + 130, open));
  Totals t;
  ASSERT_TRUE(log.totalsBetween(kNow - 10, kNow + 1000, t));
  EXPECT_EQ(t.started, 1u);
  EXPECT_EQ(t.completed, 0u);
}

TEST(FocusLog, SkipEndsTheSessionButIsNotCompleted) {
  FakeRecordIo io;
  FocusLog log(io);
  ASSERT_EQ(log.begin(kNow, 1, kWork, "", ""), R::Ok);
  ASSERT_EQ(log.end(kNow + 300, kNow + 300, false), R::Ok);
  ASSERT_EQ(log.answer(kNow + 310, Outcome::NotDone), R::Ok);
  Totals t;
  ASSERT_TRUE(log.totalsBetween(0, kNow + 1000, t));
  EXPECT_EQ(t.started, 1u);
  EXPECT_EQ(t.completed, 0u);
  EXPECT_EQ(t.notDone, 1u);
}

TEST(FocusLog, StartingAgainClosesAStaleOpenSession) {
  FakeRecordIo io;
  FocusLog log(io);
  ASSERT_EQ(log.begin(kNow, 1, kWork, "old", ""), R::Ok);
  ASSERT_EQ(log.begin(kNow + 4000, 2, kWork, "new", ""), R::Ok);
  Entry open;
  ASSERT_TRUE(log.findOpen(kNow + 4001, open));
  EXPECT_EQ(open.intent, "new");
  Totals t;
  ASSERT_TRUE(log.totalsBetween(kNow - 1, kNow + 5000, t));
  EXPECT_EQ(t.started, 2u);
}

TEST(FocusLog, CompletedOnADayCountsSessionsStartedInTheRange) {
  FakeRecordIo io;
  FocusLog log(io);
  const int64_t day = 1'790'035'200;  // a midnight
  for (int i = 0; i < 3; ++i) {
    const int64_t s = day + 3600 * (i + 1);
    ASSERT_EQ(log.begin(s, i + 1, kWork, "", ""), R::Ok);
    ASSERT_EQ(log.end(s + kWork, s + kWork, i != 1), R::Ok);  // the middle one was skipped
    ASSERT_EQ(log.answer(s + kWork + 1, Outcome::Done), R::Ok);
  }
  ASSERT_EQ(log.begin(day - 3600, 9, kWork, "", ""), R::Ok);  // yesterday evening
  ASSERT_EQ(log.end(day - 3600 + kWork, day - 3600 + kWork, true), R::Ok);
  uint32_t count = 0;
  ASSERT_TRUE(log.completedBetween(day, day + 86400, count));
  EXPECT_EQ(count, 2u);
  ASSERT_TRUE(log.completedBetween(day - 86400, day, count));
  EXPECT_EQ(count, 1u);
}

TEST(FocusLog, QueriesSpanMonths) {
  FakeRecordIo io;
  FocusLog log(io);
  const int64_t lastOfMonth = 1790798400;  // 2026-09-30 20:00 UTC
  const int64_t firstOfNext = 1790820000;  // 2026-10-01 02:00 UTC
  ASSERT_EQ(log.begin(lastOfMonth, 1, kWork, "", ""), R::Ok);
  ASSERT_EQ(log.end(lastOfMonth + kWork, lastOfMonth + kWork, true), R::Ok);
  ASSERT_EQ(log.begin(firstOfNext, 2, kWork, "", ""), R::Ok);
  ASSERT_EQ(log.end(firstOfNext + kWork, firstOfNext + kWork, true), R::Ok);
  uint32_t count = 0;
  ASSERT_TRUE(log.completedBetween(lastOfMonth - 10, firstOfNext + 10, count));
  EXPECT_EQ(count, 2u);
  EXPECT_NE(io.files.find("/.flyleaf/focus/2026-09.jsonl"), io.files.end());
  EXPECT_NE(io.files.find("/.flyleaf/focus/2026-10.jsonl"), io.files.end());
}

TEST(FocusLog, UnsetClockWritesNothing) {
  FakeRecordIo io;
  FocusLog log(io);
  EXPECT_EQ(log.begin(1000, 1, kWork, "x", ""), R::NoClock);
  EXPECT_TRUE(io.files.empty());
}

TEST(FocusLog, OpenSessionOfThePreviousMonthIsFound) {
  FakeRecordIo io;
  FocusLog log(io);
  const int64_t late = 1790811000;  // 2026-09-30 23:30 UTC
  ASSERT_EQ(log.begin(late, 1, kWork, "", ""), R::Ok);
  Entry open;
  ASSERT_TRUE(log.findOpen(late + 7200, open));  // now in October
  EXPECT_EQ(log.end(late + 7200, late + kWork, true), R::Ok);
  EXPECT_NE(io.files[kMonthFile].find("\"e\""), std::string::npos);  // appended to the start month
}

TEST(FocusLog, LongIntentIsCutOnAUtf8Boundary) {
  FakeRecordIo io;
  FocusLog log(io);
  std::string text;
  for (int i = 0; i < 150; ++i) text += "\xC3\xA9";  // 300 bytes
  ASSERT_EQ(log.begin(kNow, 1, kWork, text, ""), R::Ok);
  Entry open;
  ASSERT_TRUE(log.findOpen(kNow, open));
  EXPECT_LE(open.intent.size(), kMaxIntentBytes);
  EXPECT_EQ(open.intent.size() % 2, 0u);
}

TEST(FocusLog, UnknownMembersSurviveUpdates) {
  FakeRecordIo io;
  FocusLog log(io);
  const std::string id = "0123456789ABCDEF";
  const std::string line =
      withOutcome(withEnd(newSessionLine(id, kNow, kWork, "", ""), kNow + 5, true, kNow + 5), Outcome::Done, kNow + 6);
  Entry e;
  ASSERT_TRUE(parseEntry(line, e));
  EXPECT_EQ(e.outcome, Outcome::Done);
  const std::string extra = records::setFields(newSessionLine(id, kNow, kWork, "", ""), {{"future", "42"}});
  EXPECT_NE(withOutcome(extra, Outcome::Done, kNow + 1).find("\"future\":42"), std::string::npos);
}
