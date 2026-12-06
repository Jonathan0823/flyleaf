#include <gtest/gtest.h>

#include "FakeRecordIo.h"
#include "reading/ClockHint.h"
#include "reading/ReadingLog.h"
#include "records/RecordId.h"

using namespace reading;

namespace {

// 2026-12-05 00:00:00 UTC and the next day.
constexpr int64_t kDay = 1'796'428'800;
constexpr int64_t kDayEnd = kDay + 86400;

SessionRecord session(int64_t start, uint32_t seconds, uint32_t pages = 10, const char* book = "/a.epub",
                      bool finished = false) {
  static uint32_t n = 0;
  SessionRecord s;
  s.id = records::makeId(start * 1000, ++n);
  s.book = book;
  s.title = "A \"Title\"";
  s.start = start;
  s.end = start + seconds;
  s.seconds = seconds;
  s.pages = pages;
  s.startBp = 100;
  s.endBp = 400;
  s.finished = finished;
  return s;
}

TEST(ReadingLog, LineRoundTrips) {
  SessionRecord s = session(kDay + 100, 600, 12, "/b/é.epub", true);
  SessionRecord back;
  ASSERT_TRUE(parseLine(buildLine(s, kDay + 800), back));
  EXPECT_EQ(back.id, s.id);
  EXPECT_EQ(back.book, s.book);
  EXPECT_EQ(back.title, s.title);
  EXPECT_EQ(back.start, s.start);
  EXPECT_EQ(back.end, s.end);
  EXPECT_EQ(back.seconds, 600u);
  EXPECT_EQ(back.pages, 12u);
  EXPECT_EQ(back.startBp, 100);
  EXPECT_EQ(back.endBp, 400);
  EXPECT_TRUE(back.finished);
  EXPECT_LT(buildLine(s, kDay).size(), records::kMaxLineBytes);
}

TEST(ReadingLog, LongBookAndTitleStayUnderTheLineLimit) {
  SessionRecord s = session(kDay, 600);
  s.book = std::string(2000, 'x');
  s.title = std::string(2000, 'y');
  EXPECT_LE(buildLine(s, kDay).size(), records::kMaxLineBytes);
}

TEST(ReadingLog, RejectsOtherTypesAndMissingFields) {
  SessionRecord out;
  EXPECT_FALSE(parseLine("{\"id\":\"x\"}", out));
  records::Header h;
  h.id = records::makeId(kDay * 1000, 1);
  h.type = "task";
  h.created = h.updated = kDay;
  EXPECT_FALSE(parseLine(records::newRecordWriter(h).str("book", "b").finish(), out));
}

TEST(ReadingLog, AppendsAndSumsADay) {
  FakeRecordIo io;
  ReadingLog log(io);
  EXPECT_EQ(log.append(session(kDay + 10, 600, 20), kDay + 700), ReadingLog::Result::Ok);
  EXPECT_EQ(log.append(session(kDay + 5000, 1500, 30), kDay + 6600), ReadingLog::Result::Ok);
  EXPECT_EQ(log.append(session(kDay - 5000, 3600, 99), kDay), ReadingLog::Result::Ok);  // yesterday
  EXPECT_EQ(log.append(session(kDayEnd, 3600, 99), kDayEnd), ReadingLog::Result::Ok);   // tomorrow

  Totals t;
  ASSERT_TRUE(log.totalsBetween(kDay, kDayEnd, t));
  EXPECT_EQ(t.seconds, 2100u);
  EXPECT_EQ(t.minutes(), 35u);
  EXPECT_EQ(t.pages, 50u);
  EXPECT_EQ(t.sessions, 2u);

  uint32_t minutes = 99;
  ASSERT_TRUE(log.minutesRead(kDay, kDayEnd, minutes));
  EXPECT_EQ(minutes, 35u);
}

TEST(ReadingLog, MinutesAreWholeMinutesOfTheSummedSeconds) {
  FakeRecordIo io;
  ReadingLog log(io);
  log.append(session(kDay + 10, 90), kDay + 700);
  log.append(session(kDay + 5000, 90), kDay + 6600);
  uint32_t minutes = 0;
  ASSERT_TRUE(log.minutesRead(kDay, kDayEnd, minutes));
  EXPECT_EQ(minutes, 3u);  // 180 s, not 1 + 1
}

TEST(ReadingLog, NothingWrittenYetReadsAsZero) {
  FakeRecordIo io;
  ReadingLog log(io);
  uint32_t minutes = 7;
  ASSERT_TRUE(log.minutesRead(kDay, kDayEnd, minutes));  // nothing written yet
  EXPECT_EQ(minutes, 0u);
}

TEST(ReadingLog, WeekSpanningTwoMonthsReadsBothFiles) {
  FakeRecordIo io;
  ReadingLog log(io);
  const int64_t nov30 = 1'796'428'800 - 5 * 86400;  // 2026-11-30
  log.append(session(nov30 + 100, 600), nov30 + 800);
  log.append(session(kDay + 100, 1200), kDay + 800);
  EXPECT_EQ(io.files.size(), 2u);
  Totals t;
  ASSERT_TRUE(log.totalsBetween(nov30, kDayEnd, t));
  EXPECT_EQ(t.seconds, 1800u);
  EXPECT_EQ(t.sessions, 2u);
}

TEST(ReadingLog, BooksFinishedAreDistinct) {
  FakeRecordIo io;
  ReadingLog log(io);
  log.append(session(kDay + 10, 600, 5, "/a.epub", true), kDay + 700);
  log.append(session(kDay + 900, 600, 5, "/a.epub", true), kDay + 1500);
  log.append(session(kDay + 2000, 600, 5, "/b.epub", true), kDay + 2600);
  log.append(session(kDay + 3000, 600, 5, "/c.epub", false), kDay + 3600);
  Totals t;
  ASSERT_TRUE(log.totalsBetween(kDay, kDayEnd, t));
  EXPECT_EQ(t.booksFinished, 2u);
  EXPECT_EQ(t.sessions, 4u);
}

TEST(ReadingLog, ACutOffLastLineIsIgnored) {
  FakeRecordIo io;
  ReadingLog log(io);
  log.append(session(kDay + 10, 600), kDay + 700);
  io.files["/.flyleaf/reading/2026-12.jsonl"] += "{\"id\":\"0123456789ABCDEF\",\"t\":\"read";
  Totals t;
  ASSERT_TRUE(log.totalsBetween(kDay, kDayEnd, t));
  EXPECT_EQ(t.sessions, 1u);
  ReadingLog afterRestart(io);  // the torn tail is trimmed by the first append of a boot
  EXPECT_EQ(afterRestart.append(session(kDay + 2000, 300), kDay + 2400), ReadingLog::Result::Ok);
  ASSERT_TRUE(log.totalsBetween(kDay, kDayEnd, t));
  EXPECT_EQ(t.sessions, 2u);
}

TEST(ReadingLog, ReadErrorIsReported) {
  FakeRecordIo io;
  ReadingLog log(io);
  log.append(session(kDay + 10, 600), kDay + 700);
  io.failReads = true;
  uint32_t minutes = 5;
  EXPECT_FALSE(log.minutesRead(kDay, kDayEnd, minutes));
  EXPECT_EQ(minutes, 0u);
}

TEST(ReadingLog, UnknownFieldsFromNewerWritersAreIgnored) {
  const std::string line = buildLine(session(kDay + 10, 600), kDay + 700);
  std::string extended = line.substr(0, line.size() - 1) + ",\"future\":{\"a\":[1,2]}}";
  SessionRecord out;
  ASSERT_TRUE(parseLine(extended, out));
  EXPECT_EQ(out.seconds, 600u);
}

TEST(ClockHint, ShowsOnlyWhileASkippedSessionAndAnUnsetClock) {
  ClockHint hint;
  EXPECT_FALSE(hint.shouldShow(0));
  hint.noteSessionSkipped();
  EXPECT_TRUE(hint.shouldShow(0));
  EXPECT_TRUE(hint.shouldShow(1000));
  EXPECT_FALSE(hint.shouldShow(kDay));  // the clock has been set since
  hint.clear();
  EXPECT_FALSE(hint.shouldShow(0));
}

}  // namespace
