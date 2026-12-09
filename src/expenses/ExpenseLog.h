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
// every Record of what happened (docs/adr/0001). Showing a month reads only that month's file. Pure: file
// access goes through a RecordIo.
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
  enum class Result { Ok, NoClock, BadAmount, BadCategory, BadDay, NewerSchema, TooLarge, IoError, OutOfMemory };

  explicit ExpenseLog(records::RecordIo& io, const char* dir = kExpensesDir);

  // Saves an Expense on `day` (default: ctx.today). Needs a valid clock (ctx.valid), else NoClock and nothing is
  // written. `random` is 30 bits from the hardware RNG. The new id goes to `newId` when given.
  Result add(const tasks::DayContext& ctx, int64_t amount, std::string_view category, std::string_view note,
             uint32_t random, std::optional<int64_t> day = std::nullopt, std::string* newId = nullptr);

  // Reads one month's file once. False on a read error or when PSRAM ran out (`out` is empty then).
  bool load(int year, int month, MonthExpenses& out) const;

 private:
  records::MonthlyLog log;
};

}  // namespace expenses
