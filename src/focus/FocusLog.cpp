#include "FocusLog.h"

#include "records/JsonLine.h"
#include "records/Record.h"
#include "records/RecordId.h"

namespace focuslog {

const char* outcomeName(const Outcome outcome) {
  switch (outcome) {
    case Outcome::Done:
      return "done";
    case Outcome::Partly:
      return "part";
    case Outcome::NotDone:
      return "not";
    case Outcome::Unanswered:
      return "none";
    case Outcome::Pending:
      break;
  }
  return "";
}

namespace {
Outcome parseOutcome(const std::string& name) {
  if (name == "done") return Outcome::Done;
  if (name == "part") return Outcome::Partly;
  if (name == "not") return Outcome::NotDone;
  if (name == "none") return Outcome::Unanswered;
  return Outcome::Pending;
}

std::string quoted(std::string_view text) {
  // Reuse the writer's escaping: a one-member object, then cut the member value out.
  records::LineWriter w;
  w.str("k", text);
  const std::string line = w.finish();
  std::string_view raw;
  if (!records::fieldRaw(line, "k", raw)) return "\"\"";
  return std::string(raw);
}
}  // namespace

std::string newSessionLine(const std::string_view id, const int64_t start, const uint32_t plannedSeconds,
                           const std::string_view intent, const std::string_view taskId) {
  records::Header h;
  h.id = std::string(id);
  h.type = kType;
  h.version = kSchemaVersion;
  h.created = start;
  h.updated = start;
  records::LineWriter w = records::newRecordWriter(h);
  w.num("s", start).num("w", plannedSeconds);
  const std::string cleaned = records::truncateUtf8(intent, kMaxIntentBytes);
  if (!cleaned.empty()) w.str("intent", cleaned);
  if (!taskId.empty()) w.str("task", taskId);
  return w.finish();
}

bool parseEntry(const std::string_view line, Entry& out) {
  records::Header h;
  if (!records::parseHeader(line, h) || h.type != kType || h.isDeleted()) return false;
  Entry e;
  e.id = h.id;
  if (!records::fieldInt(line, "s", e.start)) return false;
  int64_t value = 0;
  if (records::fieldInt(line, "w", value) && value > 0) e.plannedSeconds = static_cast<uint32_t>(value);
  if (records::fieldInt(line, "e", value)) e.end = value;
  records::fieldBool(line, "ok", e.completed);
  std::string text;
  if (records::fieldString(line, "o", text)) e.outcome = parseOutcome(text);
  records::fieldString(line, "intent", e.intent);
  records::fieldString(line, "task", e.taskId);
  out = std::move(e);
  return true;
}

std::string withEnd(const std::string_view line, const int64_t end, const bool completed, const int64_t now) {
  return records::setFields(
      line, {{"u", std::to_string(now)}, {"e", std::to_string(end)}, {"ok", completed ? "true" : "false"}});
}

std::string withOutcome(const std::string_view line, const Outcome outcome, const int64_t now) {
  return records::setFields(line, {{"u", std::to_string(now)}, {"o", quoted(outcomeName(outcome))}});
}

FocusLog::FocusLog(records::RecordIo& io, const char* dir) : log(io, dir, kSchemaVersion) {}

FocusLog::Result FocusLog::mapAppend(const records::MonthlyLog::Result r) {
  using R = records::MonthlyLog::Result;
  switch (r) {
    case R::Ok:
      return Result::Ok;
    case R::NewerSchema:
      return Result::NewerSchema;
    case R::TooLarge:
      return Result::TooLarge;
    case R::OutOfMemory:
      return Result::OutOfMemory;
    case R::BadRecord:
    case R::IoError:
      break;
  }
  return Result::IoError;
}

FocusLog::Result FocusLog::appendLine(const int64_t start, const std::string& line) {
  int year = 0, month = 0;
  records::utcYearMonth(start, year, month);
  return mapAppend(log.append(year, month, line));
}

bool FocusLog::latestEntries(const int year, const int month, records::LineList& lines) const {
  records::LineList all;
  if (!log.readMonth(year, month, all)) return false;
  lines = records::MonthlyLog::latestPerId(all);
  return true;
}

bool FocusLog::findOpen(const int64_t now, Entry& out) const {
  bool readFailed = false;
  return findOpen(now, out, readFailed);
}

bool FocusLog::findOpen(const int64_t now, Entry& out, bool& readFailed) const {
  readFailed = false;
  if (!records::clockIsSane(now)) return false;
  int year = 0, month = 0;
  records::utcYearMonth(now, year, month);
  bool found = false;
  // Previous month first, so a newer open Session in this month wins.
  for (int back = 1; back >= 0; --back) {
    const int monthIndex = year * 12 + (month - 1) - back;
    const int y = monthIndex / 12;
    const int m = monthIndex % 12 + 1;
    records::LineList lines;
    if (!latestEntries(y, m, lines)) {
      readFailed = true;
      continue;
    }
    for (const auto& line : lines) {
      Entry e;
      if (!parseEntry(std::string_view(line.data(), line.size()), e) || !e.isOpen()) continue;
      if (!found || e.start >= out.start) {
        out = std::move(e);
        found = true;
      }
    }
  }
  return found;
}

FocusLog::Result FocusLog::closeOpen(const int64_t now, const int64_t endedAt, const bool setEnd, const bool completed,
                                     const Outcome outcome) {
  if (!records::clockIsSane(now)) return Result::NoClock;
  if (openState == OpenState::None) return Result::NothingOpen;
  Entry open;
  std::string line;
  if (openState == OpenState::Open) {
    open = openEntry;
    line = openLine;
  } else {
    bool readFailed = false;
    if (!findOpen(now, open, readFailed)) {
      // A month that could not be read may hold the open Session: never report "nothing open" then.
      return readFailed ? Result::IoError : Result::NothingOpen;
    }
    // Re-read the line itself: findOpen keeps the parsed fields, the raw line keeps unknown members.
    int year = 0, month = 0;
    records::utcYearMonth(open.start, year, month);
    records::LineList lines;
    if (!latestEntries(year, month, lines)) return Result::IoError;
    for (const auto& l : lines) {
      Entry e;
      if (parseEntry(std::string_view(l.data(), l.size()), e) && e.id == open.id) line.assign(l.data(), l.size());
    }
  }
  if (line.empty()) return Result::NothingOpen;
  if (setEnd && open.end == 0) {
    line = withEnd(line, endedAt, completed, now);
    if (line.empty()) return Result::IoError;
  }
  if (outcome != Outcome::Pending) {
    line = withOutcome(line, outcome, now);
    if (line.empty()) return Result::IoError;
  }
  const Result r = appendLine(open.start, line);
  if (r != Result::Ok) {
    openState = OpenState::Unknown;  // the file may hold a torn line: read it again next time
    return r;
  }
  if (outcome == Outcome::Pending && parseEntry(line, openEntry)) {
    openLine = std::move(line);
    openState = OpenState::Open;
  } else {
    openState = OpenState::None;
    openLine.clear();
  }
  return Result::Ok;
}

FocusLog::Result FocusLog::begin(const int64_t now, const uint32_t random, const uint32_t plannedSeconds,
                                 const std::string_view intent, const std::string_view taskId,
                                 std::string* const newId) {
  if (!records::clockIsSane(now)) return Result::NoClock;
  // A Session left open (a stop that could not be saved) is closed before the next one starts.
  const Result closed = closeOpen(now, now, true, false, Outcome::Unanswered);
  if (closed != Result::Ok && closed != Result::NothingOpen) return closed;
  const std::string id = records::makeId(now * 1000, random);
  const std::string line = newSessionLine(id, now, plannedSeconds, intent, taskId);
  const Result r = appendLine(now, line);
  if (r != Result::Ok) {
    openState = OpenState::Unknown;
    return r;
  }
  if (parseEntry(line, openEntry)) {
    openLine = line;
    openState = OpenState::Open;
  } else {
    openState = OpenState::Unknown;
  }
  if (newId != nullptr) *newId = id;
  return r;
}

FocusLog::Result FocusLog::end(const int64_t now, const int64_t endedAt, const bool completed) {
  return closeOpen(now, endedAt, true, completed, Outcome::Pending);
}

FocusLog::Result FocusLog::answer(const int64_t now, const Outcome outcome) {
  if (outcome == Outcome::Pending) return Result::NothingOpen;
  return closeOpen(now, now, false, false, outcome);
}

FocusLog::Result FocusLog::closeUnanswered(const int64_t now) {
  return closeOpen(now, now, true, false, Outcome::Unanswered);
}

bool FocusLog::totalsBetween(const int64_t from, const int64_t to, Totals& out) const {
  out = Totals();
  if (to <= from || !records::clockIsSane(to)) return true;
  int y0 = 0, m0 = 0, y1 = 0, m1 = 0;
  records::utcYearMonth(from < records::kMinSaneEpoch ? records::kMinSaneEpoch : from, y0, m0);
  records::utcYearMonth(to - 1, y1, m1);
  bool ok = true;
  for (int y = y0, m = m0; y < y1 || (y == y1 && m <= m1); m == 12 ? (++y, m = 1) : ++m) {
    records::LineList lines;
    if (!latestEntries(y, m, lines)) {
      ok = false;
      continue;
    }
    for (const auto& line : lines) {
      Entry e;
      if (!parseEntry(std::string_view(line.data(), line.size()), e)) continue;
      if (e.start < from || e.start >= to) continue;
      ++out.started;
      if (e.completed) ++out.completed;
      if (e.outcome == Outcome::Done) ++out.done;
      if (e.outcome == Outcome::Partly) ++out.partly;
      if (e.outcome == Outcome::NotDone) ++out.notDone;
    }
  }
  return ok;
}

bool FocusLog::completedBetween(const int64_t from, const int64_t to, uint32_t& count) const {
  Totals t;
  const bool ok = totalsBetween(from, to, t);
  count = t.completed;
  return ok;
}

}  // namespace focuslog
