#include "ExpenseLog.h"

#include <algorithm>

#include "records/RecordId.h"

namespace expenses {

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

  const std::string id = records::makeId(ctx.now * 1000, random);
  const std::string line = newExpenseLine(id, ctx.now, amount, cat, cleanNote(note), ctx.now, when);
  int year = 0, month = 0, dom = 0;
  tasks::civilOfDay(when, year, month, dom);
  switch (log.append(year, month, line)) {
    case records::MonthlyLog::Result::Ok:
      if (newId) *newId = id;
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

bool ExpenseLog::load(int year, int month, MonthExpenses& out) const {
  out.year = year;
  out.month = month;
  out.items.clear();
  records::LineList lines;
  if (!log.readMonth(year, month, lines)) return false;
  const records::LineList latest = records::MonthlyLog::latestPerId(lines);
  if (log.lastReadRanOutOfMemory()) return false;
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
    if (a.at != b.at) return a.at > b.at;
    return std::string_view(a.id) > std::string_view(b.id);
  });
  return true;
}

}  // namespace expenses
