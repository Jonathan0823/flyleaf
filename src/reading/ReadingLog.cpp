#include "ReadingLog.h"

#include <algorithm>
#include <set>
#include <utility>

#include "records/JsonLine.h"
#include "records/Record.h"

namespace reading {

namespace {
constexpr int kMaxMonths = 3;

uint32_t clampU32(const int64_t v) { return v < 0 ? 0 : static_cast<uint32_t>(std::min<int64_t>(v, UINT32_MAX)); }
}  // namespace

std::string buildLine(const SessionRecord& s, const int64_t now) {
  records::Header h;
  h.id = s.id;
  h.type = kType;
  h.version = kSchemaVersion;
  h.created = now;
  h.updated = now;
  auto w = records::newRecordWriter(h);
  w.str("book", records::truncateUtf8(s.book, kMaxBookBytes))
      .str("title", records::truncateUtf8(s.title, kMaxTitleBytes))
      .num("s", s.start)
      .num("e", s.end)
      .num("d", s.seconds)
      .num("pg", s.pages)
      .num("sp", s.startBp)
      .num("ep", s.endBp);
  if (s.finished) w.boolean("fin", true);
  return w.finish();
}

bool parseLine(const std::string_view line, SessionRecord& out) {
  records::Header h;
  if (!records::parseHeader(line, h) || h.type != kType || h.isDeleted()) return false;
  int64_t start = 0, end = 0, seconds = 0, pages = 0, sp = 0, ep = 0;
  SessionRecord r;
  if (!records::fieldString(line, "book", r.book)) return false;
  if (!records::fieldInt(line, "s", start) || !records::fieldInt(line, "e", end) ||
      !records::fieldInt(line, "d", seconds)) {
    return false;
  }
  records::fieldString(line, "title", r.title);
  records::fieldInt(line, "pg", pages);
  records::fieldInt(line, "sp", sp);
  records::fieldInt(line, "ep", ep);
  records::fieldBool(line, "fin", r.finished);
  r.id = h.id;
  r.start = start;
  r.end = end;
  r.seconds = clampU32(seconds);
  r.pages = clampU32(pages);
  r.startBp = static_cast<uint16_t>(std::clamp<int64_t>(sp, 0, 10000));
  r.endBp = static_cast<uint16_t>(std::clamp<int64_t>(ep, 0, 10000));
  out = std::move(r);
  return true;
}

namespace {
// Adds the sessions of one month's lines that started in [from, to). A session never spans two files, so
// months can be summed one at a time (no combined list); finished books are collected across months.
void accumulate(const records::LineList& lines, const int64_t from, const int64_t to, Totals& t,
                std::set<std::string>& finishedBooks) {
  for (const auto& line : records::MonthlyLog::latestPerId(lines)) {
    SessionRecord s;
    if (!parseLine(line, s) || s.start < from || s.start >= to) continue;
    t.seconds += s.seconds;
    t.pages += s.pages;
    ++t.sessions;
    if (s.finished) finishedBooks.insert(s.book);
  }
  t.booksFinished = static_cast<uint32_t>(finishedBooks.size());
}
}  // namespace

Totals totalsBetween(const records::LineList& lines, const int64_t from, const int64_t to) {
  Totals t;
  std::set<std::string> finishedBooks;
  accumulate(lines, from, to, t, finishedBooks);
  return t;
}

ReadingLog::ReadingLog(records::RecordIo& io, const char* dir) : log(io, dir, kSchemaVersion) {}

ReadingLog::Result ReadingLog::append(const SessionRecord& s, const int64_t now) {
  int year = 0, month = 0;
  records::utcYearMonth(s.start, year, month);
  return log.append(year, month, buildLine(s, now));
}

bool ReadingLog::totalsBetween(const int64_t from, const int64_t to, Totals& out) const {
  out = Totals{};
  if (to <= from) return true;
  int year = 0, month = 0, lastYear = 0, lastMonth = 0;
  records::utcYearMonth(from, year, month);
  records::utcYearMonth(to - 1, lastYear, lastMonth);
  std::set<std::string> finishedBooks;
  for (int i = 0; i < kMaxMonths; ++i) {
    records::LineList lines;
    if (!log.readMonth(year, month, lines)) {
      out = Totals{};
      return false;
    }
    accumulate(lines, from, to, out, finishedBooks);
    if (year == lastYear && month == lastMonth) break;
    if (++month > 12) {
      month = 1;
      ++year;
    }
  }
  return true;
}

bool ReadingLog::minutesRead(const int64_t dayStart, const int64_t dayEnd, uint32_t& minutes) const {
  Totals t;
  const bool ok = totalsBetween(dayStart, dayEnd, t);
  minutes = ok ? t.minutes() : 0;
  return ok;
}

}  // namespace reading
