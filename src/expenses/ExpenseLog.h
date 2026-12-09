#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "ExpenseRules.h"
#include "records/MonthlyLog.h"
#include "tasks/TaskRules.h"

// Expenses on the card: one file per month of the Expense's Day, /.flyleaf/expenses/YYYY-MM.jsonl, appended like
// every Record of what happened (docs/adr/0001). Showing a month reads only its file. Pure: file access is a RecordIo.
namespace expenses {

constexpr char kExpensesDir[] = "/.flyleaf/expenses";

// One month's live Expenses, newest first (by time, then by id), held in PSRAM.
struct MonthExpenses {
  using List = std::vector<Expense, records::PsramAllocator<Expense>>;
  int year = 0;
  int month = 0;
  List items;
  int64_t total() const { return monthTotal(items); }
  int64_t totalOn(int64_t day) const { return dayTotal(items, day); }
};

class ExpenseLog {
 public:
  enum class Result {
    Ok,
    NoClock,
    BadAmount,
    BadCategory,
    BadDay,
    NewerSchema,
    TooLarge,
    IoError,
    OutOfMemory,
    NotFound
  };

  // What an edit changes; a member left empty stays as it was. `day` may be in another month (a move).
  struct Edit {
    std::optional<int64_t> amount;
    std::optional<std::string> category;
    std::optional<std::string> note;
    std::optional<int64_t> day;
  };

  explicit ExpenseLog(records::RecordIo& io, const char* dir = kExpensesDir);

  // Saves an Expense on `day` (default: ctx.today); NoClock without a valid clock. `random` is 30 bits; the next
  // ones are tried when the id is already in the month. The new id goes to `newId` when given.
  Result add(const tasks::DayContext& ctx, int64_t amount, std::string_view category, std::string_view note,
             uint32_t random, std::optional<int64_t> day = std::nullopt, std::string* newId = nullptr);

  // Appends a line with the same id, the changes and rev + 1; the newest line wins. Unknown members are kept byte
  // for byte. A Day in another month is written there first, then a tombstone in the old month. Checks as add();
  // NotFound when `current` is no longer live in its month.
  Result edit(const tasks::DayContext& ctx, const Expense& current, const Edit& change);

  // Appends a tombstone (rev + 1) for `current`.
  Result remove(const tasks::DayContext& ctx, const Expense& current);

  // Reads one month's file once. False on a read error or when PSRAM ran out (`out` is empty then).
  bool load(int year, int month, MonthExpenses& out) const;

 private:
  using Fields = std::vector<std::pair<std::string, std::string>>;
  bool latestLine(const Expense& current, std::string& line, Result& error) const;
  static Result convert(records::MonthlyLog::Result r);
  Result freshId(int64_t now, uint32_t random, int year, int month, std::string& id) const;
  static Result tombstoneLine(const tasks::DayContext& ctx, const std::string& line, std::string& marked);
  Result tombstone(const tasks::DayContext& ctx, const std::string& line, int year, int month);

  records::MonthlyLog log;
};

}  // namespace expenses
