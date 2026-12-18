#pragma once

#include <cstdint>
#include <cstring>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "Currency.h"
#include "records/PsramAllocator.h"

// Expense Records (GLOSSARY.md: Expense, Category; docs/adr/0001: Expenses). Pure: no firmware headers,
// host-tested in test/expenses. An Expense is a Record of type "expense", schema version 1:
//   {"id","t":"expense","v":1,"c","u"[,"del"],"rev":1,"amount":25000,"cur":"IDR","cat":"Food","note":"...","at":<epoch>,"day":"YYYY-MM-DD"}
// "amount" is in the smallest unit of "cur" (whole rupiah for IDR, cents for USD; see Currency.h), "cur" the ISO code
// the Expense was saved with (kept per record; a record without one reads as IDR), "day" the local Day it belongs to,
// "at" the UTC epoch it happened.
namespace expenses {

constexpr char kType[] = "expense";
constexpr uint32_t kSchemaVersion = 1;
constexpr int64_t kMinAmount = 1;
constexpr int64_t kMaxAmount = 999'999'999;
constexpr size_t kMaxCategoryBytes = 24;
constexpr size_t kMaxNoteBytes = 80;
constexpr size_t kMaxRecentNotes = 8;  // the most recentNotes returns
constexpr int kMonthsBack = 12;

// The notes recentNotes picked, most recent first, in fixed storage. A note longer than kMaxNoteBytes is cut at a
// character boundary.
struct RecentNotes {
  size_t count = 0;
  char text[kMaxRecentNotes][kMaxNoteBytes + 1] = {};

  size_t size() const { return count; }
  bool empty() const { return count == 0; }
  const char* c_str(size_t i) const { return text[i]; }
  std::string_view operator[](size_t i) const { return text[i]; }
};

struct Expense {
  char id[17] = {};
  int64_t amount = 0;                       // minor units of `cur`
  char cur[kMaxCurrencyChars + 1] = "IDR";  // never empty; may be a code that is not in the table
  records::PsramString category;
  records::PsramString note;
  int64_t at = 0;   // UTC epoch seconds
  int64_t day = 0;  // local Day (tasks::dayOf)
  int64_t created = 0;
  int64_t updated = 0;  // last save, UTC epoch seconds (last write wins in the web API)
  uint32_t version = 1;
  uint32_t rev = 1;  // goes up by one on every change (docs/adr/0001)
};

// The currency an Expense was saved in: its "cur" as text (never longer than the buffer, whatever the record held).
inline std::string_view currencyOf(const Expense& e) { return std::string_view(e.cur, strnlen(e.cur, sizeof(e.cur))); }

bool amountValid(int64_t amount);

// A copy of the plain members (id, amount, times, Day, version, rev); Category and note are left empty, so nothing
// is allocated and nothing can run out of PSRAM. Enough for ExpenseLog::edit and remove, which find the Expense by
// its id and Day.
Expense withoutText(const Expense& e);

// Trimmed and cut on a UTF-8 character boundary (24 and 80 bytes).
std::string cleanCategory(std::string_view name);
std::string cleanNote(std::string_view note);

enum class DayCheck : uint8_t { Ok, Future, TooOld };
// Today or earlier, and no further back than the same date twelve months ago (29 Feb falls back to 28 Feb).
DayCheck checkDay(int64_t day, int64_t today);

// `category` and `note` must already be cleaned; an empty note is left out. `currency` is written as "cur" and must
// pass currencyCodeValid (anything else is written as IDR).
std::string newExpenseLine(std::string_view id, int64_t now, int64_t amount, std::string_view category,
                           std::string_view note, int64_t at, int64_t day,
                           std::string_view currency = kDefaultCurrency);

// False for a line that isn't a valid Expense (a deleted one still parses; the log drops those).
// `outOfMemory` is set when the line was valid but PSRAM ran out.
bool parseExpense(std::string_view line, Expense& out, bool* outOfMemory = nullptr);

// The distinct, non-empty notes of `category` (compared exactly as saved), most recent first (by Day, then by the time
// it was saved), at most `limit` (and kMaxRecentNotes). Expenses of other Categories are ignored. `expenses` holds live
// Expenses only (ExpenseLog::load drops deleted ones). The result is fixed storage: it allocates nothing, so low memory
// cannot fail it. Pure; for the Note step of the entry screen.
RecentNotes recentNotes(std::span<const Expense> expenses, std::string_view category, size_t limit);

// Totals count only Expenses saved in `currency`: different currencies are never added together.
int64_t monthTotal(std::span<const Expense> expenses, std::string_view currency = kDefaultCurrency);
int64_t dayTotal(std::span<const Expense> expenses, int64_t day, std::string_view currency = kDefaultCurrency);
// How many Expenses are in a currency other than `currency` ("+N in other currencies").
int countOtherCurrency(std::span<const Expense> expenses, std::string_view currency = kDefaultCurrency);

}  // namespace expenses
