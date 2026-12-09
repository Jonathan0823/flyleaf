#include "ExpenseLog.h"

#include <algorithm>

#include "records/RecordId.h"

namespace expenses {

namespace {
constexpr uint32_t kIdAttempts = 8;
}

ExpenseLog::ExpenseLog(records::RecordIo& io, const char* dir) : log(io, dir, kSchemaVersion) {}

ExpenseLog::Result ExpenseLog::add(const tasks::DayContext& ctx, int64_t amount, std::string_view category,
                                   std::string_view note, uint32_t random, std::optional<int64_t> day,
                                   std::string* newId) {
  if (!ctx.valid || !records::clockIsSane(ctx.now)) return Result::NoClock;
  if (!amountValid(amount)) return Result::BadAmount;
  const std::string cat = cleanCategory(category);
  if (cat.empty()) return Result::BadCategory;
  const int64_t when = day.value_or(ctx.today);
  if (checkDay(when, ctx.today) != DayCheck::Ok || !tasks::dayIsStorable(when)) return Result::BadDay;

  int year = 0, month = 0, dom = 0;
  tasks::civilOfDay(when, year, month, dom);
  std::string id;
  const Result fresh = freshId(ctx.now, random, year, month, id);
  if (fresh != Result::Ok) return fresh;
  const std::string line = newExpenseLine(id, ctx.now, amount, cat, cleanNote(note), ctx.now, when);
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

// The newest line of `current`'s id in the month of its Day, when it is live.
bool ExpenseLog::latestLine(const Expense& current, std::string& line, Result& error) const {
  int year = 0, month = 0, dom = 0;
  tasks::civilOfDay(current.day, year, month, dom);
  records::LineList lines;
  if (!log.readMonth(year, month, lines)) {
    error = log.lastReadRanOutOfMemory() ? Result::OutOfMemory : Result::IoError;
    return false;
  }
  bool oom = false;
  const records::LineList latest = records::MonthlyLog::latestPerId(lines, true, &oom);
  if (oom) {
    error = Result::OutOfMemory;
    return false;
  }
  error = Result::NotFound;
  for (const records::PsramString& candidate : latest) {
    records::Header h;
    const std::string_view text(candidate.data(), candidate.size());
    if (!records::parseHeader(text, h) || h.id != current.id) continue;
    if (h.isDeleted()) return false;
    line.assign(text);
    return true;
  }
  return false;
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
  if (moved) {
    // The old month must take its tombstone, or the move would leave the Expense in both months.
    std::string marked;
    const Result built = tombstoneLine(ctx, old, marked);
    if (built != Result::Ok) return built;
    const Result room = convert(log.hasRoomFor(oldYear, oldMonth, marked.size()));
    if (room != Result::Ok) return room;
  }
  const Result written = convert(log.append(newYear, newMonth, line));
  if (written != Result::Ok || !moved) return written;
  // A move: the new month has it first, so a cut between the two writes leaves a duplicate, never a loss.
  return tombstone(ctx, old, oldYear, oldMonth);
}

ExpenseLog::Result ExpenseLog::remove(const tasks::DayContext& ctx, const Expense& current) {
  if (!ctx.valid || !records::clockIsSane(ctx.now)) return Result::NoClock;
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
