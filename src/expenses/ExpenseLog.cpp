#include "ExpenseLog.h"

#include <algorithm>
#include <cstdio>

#include "records/RecordId.h"

namespace expenses {

namespace {
constexpr uint32_t kIdAttempts = 8;
}

ExpenseLog::ExpenseLog(records::RecordIo& ioRef, const char* dir)
    : io(ioRef), journalPath(std::string(dir) + "/" + kMoveJournal), log(ioRef, dir, kSchemaVersion) {}

ExpenseLog::Result ExpenseLog::add(const tasks::DayContext& ctx, int64_t amount, std::string_view category,
                                   std::string_view note, uint32_t random, std::optional<int64_t> day,
                                   std::string* newId, std::string_view currency) {
  if (!ctx.valid || !records::clockIsSane(ctx.now)) return Result::NoClock;
  if (!amountValid(amount)) return Result::BadAmount;
  if (!currencyCodeValid(currency)) return Result::BadCurrency;
  const std::string cat = cleanCategory(category);
  if (cat.empty()) return Result::BadCategory;
  const int64_t when = day.value_or(ctx.today);
  if (checkDay(when, ctx.today) != DayCheck::Ok || !tasks::dayIsStorable(when)) return Result::BadDay;

  int year = 0, month = 0, dom = 0;
  tasks::civilOfDay(when, year, month, dom);
  std::string id;
  const Result fresh = freshId(ctx.now, random, year, month, id);
  if (fresh != Result::Ok) return fresh;
  const std::string line = newExpenseLine(id, ctx.now, amount, cat, cleanNote(note), ctx.now, when, currency);
  const Result r = convert(log.append(year, month, line));
  if (r == Result::Ok && newId) *newId = id;
  return r;
}

// An id no line of the month has: a repeated id would replace that Expense (the newest line wins).
ExpenseLog::Result ExpenseLog::freshId(int64_t now, uint32_t random, int year, int month, std::string& id) const {
  records::LineList lines;
  if (!log.readMonth(year, month, lines)) return log.lastReadRanOutOfMemory() ? Result::OutOfMemory : Result::IoError;
  for (uint32_t attempt = 0; attempt < kIdAttempts; ++attempt) {
    id = records::makeId(now * 1000, (random + attempt) & 0x3FFFFFFFu);
    bool taken = false;
    for (const records::PsramString& line : lines) {
      records::Header h;
      if (records::parseHeader(std::string_view(line.data(), line.size()), h) && h.id == id) {
        taken = true;
        break;
      }
    }
    if (!taken) return Result::Ok;
  }
  return Result::IoError;
}

ExpenseLog::Result ExpenseLog::convert(records::MonthlyLog::Result r) {
  switch (r) {
    case records::MonthlyLog::Result::Ok:
      return Result::Ok;
    case records::MonthlyLog::Result::NewerSchema:
      return Result::NewerSchema;
    case records::MonthlyLog::Result::TooLarge:
      return Result::TooLarge;
    case records::MonthlyLog::Result::OutOfMemory:
      return Result::OutOfMemory;
    case records::MonthlyLog::Result::BadRecord:
    case records::MonthlyLog::Result::IoError:
      break;
  }
  return Result::IoError;
}

ExpenseLog::Result ExpenseLog::newestLine(int year, int month, std::string_view id, std::string& line,
                                          bool& found) const {
  found = false;
  records::LineList lines;
  if (!log.readMonth(year, month, lines)) return log.lastReadRanOutOfMemory() ? Result::OutOfMemory : Result::IoError;
  // The lines are oldest first, so the last one with the id is the newest.
  for (auto it = lines.rbegin(); it != lines.rend(); ++it) {
    records::Header h;
    const std::string_view text(it->data(), it->size());
    if (!records::parseHeader(text, h) || h.id != id) continue;
    line.assign(text);
    found = true;
    break;
  }
  return Result::Ok;
}

// The newest line of `current`'s id in the month of its Day, when it is live.
bool ExpenseLog::latestLine(const Expense& current, std::string& line, Result& error) const {
  int year = 0, month = 0, dom = 0;
  tasks::civilOfDay(current.day, year, month, dom);
  bool found = false;
  error = newestLine(year, month, std::string_view(current.id), line, found);
  if (error != Result::Ok) return false;
  error = Result::NotFound;
  records::Header h;
  return found && records::parseHeader(line, h) && !h.isDeleted();
}

bool ExpenseLog::writeJournal(int fromYear, int fromMonth, int toYear, int toMonth, const std::string& deletedLine) {
  char head[32];
  snprintf(head, sizeof(head), "move %04d-%02d %04d-%02d\n", fromYear, fromMonth, toYear, toMonth);
  // Written whole or not at all as far as resumeMove() can tell: it needs the closing line break.
  return io.writeFile(journalPath.c_str(), std::string(head) + deletedLine + "\n");
}

ExpenseLog::Result ExpenseLog::resumeMove() {
  records::PsramString data;
  const auto r = io.readAll(journalPath.c_str(), records::kMaxLineBytes + 64, data);
  if (r == records::RecordIo::ReadResult::Missing) return Result::Ok;
  if (r == records::RecordIo::ReadResult::OutOfMemory) return Result::OutOfMemory;
  if (r != records::RecordIo::ReadResult::Ok) return Result::IoError;

  // A journal cut short was being written before the move began: the old month still has the Expense.
  int fromYear = 0, fromMonth = 0, toYear = 0, toMonth = 0;
  const std::string_view text(data.data(), data.size());
  const size_t headEnd = text.find('\n');
  records::Header marked;
  std::string deletedLine;
  const bool whole = headEnd != std::string_view::npos && text.size() > headEnd + 1 && text.back() == '\n' &&
                     sscanf(std::string(text.substr(0, headEnd)).c_str(), "move %4d-%2d %4d-%2d", &fromYear, &fromMonth,
                            &toYear, &toMonth) == 4;
  if (whole) deletedLine.assign(text.substr(headEnd + 1, text.size() - headEnd - 2));
  if (!whole || !records::parseHeader(deletedLine, marked) || !marked.isDeleted()) {
    io.remove(journalPath.c_str());
    return Result::Ok;
  }

  // The new month must have the Expense (live or since deleted), or the move never landed and the old copy stays.
  std::string line;
  bool found = false;
  Result read = newestLine(toYear, toMonth, marked.id, line, found);
  if (read != Result::Ok) return read;
  if (found) {
    read = newestLine(fromYear, fromMonth, marked.id, line, found);
    if (read != Result::Ok) return read;
    // Only the very line the tombstone was made from: an old copy edited since then is kept.
    records::Header current;
    int64_t rev = 0, markedRev = 0;
    if (found && records::parseHeader(line, current) && !current.isDeleted() && records::fieldInt(line, "rev", rev) &&
        records::fieldInt(deletedLine, "rev", markedRev) && rev + 1 == markedRev) {
      const Result cleaned = convert(log.append(fromYear, fromMonth, deletedLine));
      if (cleaned != Result::Ok) return cleaned;
    }
  }
  io.remove(journalPath.c_str());
  return Result::Ok;
}

ExpenseLog::Result ExpenseLog::tombstoneLine(const tasks::DayContext& ctx, const std::string& line,
                                             std::string& marked) {
  int64_t rev = 1;
  records::fieldInt(line, "rev", rev);
  const std::string deleted = records::withDeleted(line, ctx.now);
  if (deleted.empty()) return Result::IoError;
  marked = records::setFields(deleted, {{"rev", std::to_string(rev + 1)}});
  if (marked.empty()) return Result::IoError;
  return Result::Ok;
}

ExpenseLog::Result ExpenseLog::tombstone(const tasks::DayContext& ctx, const std::string& line, int year, int month) {
  std::string marked;
  const Result built = tombstoneLine(ctx, line, marked);
  if (built != Result::Ok) return built;
  return convert(log.append(year, month, marked));
}

ExpenseLog::Result ExpenseLog::edit(const tasks::DayContext& ctx, const Expense& current, const Edit& change) {
  if (!ctx.valid || !records::clockIsSane(ctx.now)) return Result::NoClock;
  // An unfinished move first: its journal must not be overwritten, and its check reads the old copy's rev.
  const Result pending = resumeMove();
  if (pending != Result::Ok) return pending;
  if (change.amount && !amountValid(*change.amount)) return Result::BadAmount;
  std::string category;
  if (change.category) {
    category = cleanCategory(*change.category);
    if (category.empty()) return Result::BadCategory;
  }
  if (change.day && (checkDay(*change.day, ctx.today) != DayCheck::Ok || !tasks::dayIsStorable(*change.day))) {
    return Result::BadDay;
  }
  std::string old;
  Result error = Result::IoError;
  if (!latestLine(current, old, error)) return error;

  int64_t rev = 1;
  records::fieldInt(old, "rev", rev);
  Fields fields = {{"u", std::to_string(ctx.now)}, {"rev", std::to_string(rev + 1)}};
  if (change.amount) fields.emplace_back("amount", std::to_string(*change.amount));
  if (change.category) fields.emplace_back("cat", records::quoteString(category));
  if (change.note) fields.emplace_back("note", records::quoteString(cleanNote(*change.note)));
  if (change.day) fields.emplace_back("day", records::quoteString(tasks::formatDay(*change.day)));
  const std::string line = records::setFields(old, fields);
  if (line.empty() || line.size() > records::kMaxLineBytes) return Result::TooLarge;

  int oldYear = 0, oldMonth = 0, newYear = 0, newMonth = 0, dom = 0;
  tasks::civilOfDay(current.day, oldYear, oldMonth, dom);
  tasks::civilOfDay(change.day.value_or(current.day), newYear, newMonth, dom);
  const bool moved = newYear != oldYear || newMonth != oldMonth;
  if (!moved) return convert(log.append(newYear, newMonth, line));

  // The old month must take its tombstone, or the move would leave the Expense in both months.
  std::string marked;
  const Result built = tombstoneLine(ctx, old, marked);
  if (built != Result::Ok) return built;
  const Result room = convert(log.hasRoomFor(oldYear, oldMonth, marked.size()));
  if (room != Result::Ok) return room;
  // The new month has it first, so a cut between the two writes leaves a duplicate, never a loss; the journal
  // lets resumeMove() remove that duplicate later.
  if (!writeJournal(oldYear, oldMonth, newYear, newMonth, marked)) {
    io.remove(journalPath.c_str());
    return Result::IoError;
  }
  const Result written = convert(log.append(newYear, newMonth, line));
  if (written != Result::Ok) {
    io.remove(journalPath.c_str());  // the new month was rolled back: nothing to finish
    return written;
  }
  const Result cleaned = convert(log.append(oldYear, oldMonth, marked));
  if (cleaned == Result::Ok) io.remove(journalPath.c_str());  // a remove that fails leaves a harmless no-op
  return cleaned;
}

ExpenseLog::Result ExpenseLog::remove(const tasks::DayContext& ctx, const Expense& current) {
  if (!ctx.valid || !records::clockIsSane(ctx.now)) return Result::NoClock;
  const Result pending = resumeMove();
  if (pending != Result::Ok) return pending;
  std::string old;
  Result error = Result::IoError;
  if (!latestLine(current, old, error)) return error;
  int year = 0, month = 0, dom = 0;
  tasks::civilOfDay(current.day, year, month, dom);
  return tombstone(ctx, old, year, month);
}

bool ExpenseLog::load(int year, int month, MonthExpenses& out) const {
  out.year = year;
  out.month = month;
  out.items.clear();
  records::LineList lines;
  if (!log.readMonth(year, month, lines)) return false;
  bool latestOom = false;
  const records::LineList latest = records::MonthlyLog::latestPerId(lines, false, &latestOom);
  if (latestOom) return false;
  for (const records::PsramString& line : latest) {
    Expense e;
    bool oom = false;
    if (!parseExpense(line, e, &oom)) {
      if (oom) {
        out.items.clear();
        return false;
      }
      continue;
    }
    // Only this month's own Expenses: a stray line from elsewhere is not shown here.
    int y = 0, m = 0, d = 0;
    tasks::civilOfDay(e.day, y, m, d);
    if (y != year || m != month) continue;
    if (!records::reserveOneMore(out.items)) {
      out.items.clear();
      return false;
    }
    out.items.push_back(std::move(e));
  }
  std::stable_sort(out.items.begin(), out.items.end(), [](const Expense& a, const Expense& b) {
    if (a.day != b.day) return a.day > b.day;  // grouped by Day, newest Day first
    if (a.at != b.at) return a.at > b.at;
    return std::string_view(a.id) > std::string_view(b.id);
  });
  return true;
}

}  // namespace expenses
