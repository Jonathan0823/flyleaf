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
// In the Expenses directory while a move between months is half done: "move YYYY-MM YYYY-MM\n<tombstone>\n" (the
// old month, the new month, the old month's tombstone line).
constexpr char kMoveJournal[] = "move.pending";

// One month's live Expenses, newest first (by time, then by id), held in PSRAM.
struct MonthExpenses {
  using List = std::vector<Expense, records::PsramAllocator<Expense>>;
  int year = 0;
  int month = 0;
  List items;
  // Only Expenses saved in `currency` are added; countOther() is how many were left out.
  int64_t total(std::string_view currency = kDefaultCurrency) const { return monthTotal(items, currency); }
  int64_t totalOn(int64_t day, std::string_view currency = kDefaultCurrency) const {
    return dayTotal(items, day, currency);
  }
  int countOther(std::string_view currency = kDefaultCurrency) const { return countOtherCurrency(items, currency); }
};

class ExpenseLog {
 public:
  enum class Result {
    Ok,
    NoClock,
    BadAmount,
    BadCategory,
    BadDay,
    BadCurrency,  // not a well-formed currency code (currencyCodeValid)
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
  // ones are tried when the id is already in the month. The new id goes to `newId` when given. `amount` is in the
  // minor units of `currency` (saved as the Expense's "cur"; BadCurrency when it is not well-formed).
  Result add(const tasks::DayContext& ctx, int64_t amount, std::string_view category, std::string_view note,
             uint32_t random, std::optional<int64_t> day = std::nullopt, std::string* newId = nullptr,
             std::string_view currency = kDefaultCurrency);

  // Appends a line with the same id, the changes and rev + 1; the newest line wins. Unknown members are kept byte
  // for byte. A Day in another month is written there first, then a tombstone in the old month; a move journal
  // (kMoveJournal) written before either lets resumeMove() finish the old month after a failure or a power cut.
  // Checks as add(); NotFound when `current` is no longer live in its month. Reads only `current`'s id and Day.
  Result edit(const tasks::DayContext& ctx, const Expense& current, const Edit& change);

  // Appends a tombstone (rev + 1) for `current`. Reads only its id and Day.
  Result remove(const tasks::DayContext& ctx, const Expense& current);

  // Finishes a month move a failure or a power cut interrupted: when the new month has the Expense and the old one
  // still holds it unchanged, the old month gets its tombstone. Then the journal goes. Ok when there was nothing
  // to do. edit() and remove() call it first; screens call it before they load a month.
  Result resumeMove();

  // Reads one month's file once. False on a read error or when PSRAM ran out (`out` is empty then).
  bool load(int year, int month, MonthExpenses& out) const;

 private:
  using Fields = std::vector<std::pair<std::string, std::string>>;
  bool latestLine(const Expense& current, std::string& line, Result& error) const;
  // The newest line of `id` in the month, deleted or not; `found` is false when the month has none.
  Result newestLine(int year, int month, std::string_view id, std::string& line, bool& found) const;
  bool writeJournal(int fromYear, int fromMonth, int toYear, int toMonth, const std::string& deletedLine);
  static Result convert(records::MonthlyLog::Result r);
  Result freshId(int64_t now, uint32_t random, int year, int month, std::string& id) const;
  static Result tombstoneLine(const tasks::DayContext& ctx, const std::string& line, std::string& marked);
  Result tombstone(const tasks::DayContext& ctx, const std::string& line, int year, int month);

  records::RecordIo& io;
  std::string journalPath;
  records::MonthlyLog log;
};

}  // namespace expenses
