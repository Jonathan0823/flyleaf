#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>

// The Currency table and the one amount formatter every Expenses screen uses (issue #193). Pure: no firmware
// headers, host-tested in test/expenses. Amounts are whole numbers in the currency's smallest unit ("minor units":
// cents for USD, whole rupiah for IDR).
namespace expenses {

constexpr char kDefaultCurrency[] = "IDR";
// Longest currency code kept in an Expense ("cur"); the table only has 3-letter ISO codes.
constexpr size_t kMaxCurrencyChars = 7;

struct Currency {
  const char* code;    // ISO 4217, upper case
  const char* symbol;  // UTF-8; the ISO code where the interface font has no glyph (CurrencyTest checks the glyphs)
  bool symbolAfter;    // "4,50 €" rather than "€4.50"
  bool symbolSpace;    // a space between the symbol and the number ("Rp 25.000", "$4.50")
  char thousands;      // 0 = none
  char decimal;        // the decimal mark; ignored when decimals == 0
  uint8_t decimals;    // 0-2
};

// Append-only table (like src/util/Timezones.cpp): the setting stores the ISO code, not the index.
size_t currencyCount();
const Currency& currencyAt(size_t index);  // index < currencyCount()
// The table entry for an ISO code (exact, upper case); nullptr for any other text.
const Currency* findCurrency(std::string_view code);
// The entry for `code`, or IDR's entry when it is not in the table. Use `isKnownCurrency` to tell them apart.
const Currency& currencyOrDefault(std::string_view code);
inline bool isKnownCurrency(std::string_view code) { return findCurrency(code) != nullptr; }
// Index of `code` in the table, or -1.
int currencyIndex(std::string_view code);

// Number of decimals of `code`: its entry's, 0 for a currency not in the table.
int currencyDecimals(std::string_view code);
// 10^decimals: how many minor units make one major unit (1 for IDR, 100 for USD).
int64_t minorPerMajor(std::string_view code);

// A well-formed code for an Expense record: 1 to 7 characters of A-Z, a-z or 0-9. A code that is well-formed but not in
// the table ("XYZ") is kept and shown as "XYZ 1234" (0 decimals).
bool currencyCodeValid(std::string_view code);

// Writes the amount as "Rp 25.000", "$4.50", "4,50 €" ... NUL-terminated into `out`, cut when it does not fit.
// Returns the length written (without the NUL). No allocation, so a repaint can call it. A negative amount gets a
// leading "-". A currency not in the table: "XYZ 1234" (code, space, plain digits).
size_t formatAmount(std::span<char> out, int64_t amount, std::string_view code);
std::string formatAmount(int64_t amount, std::string_view code);

// As formatAmount for an amount still being typed: only `fractionShown` (0..decimals) fraction digits of `amount`
// are written, and the decimal mark alone when `fractionShown` is 0 and `mark` is true. With 0 digits and no mark
// the number is whole ("$4"). formatAmount is the full form (fractionShown == decimals, mark true).
size_t formatAmountPartial(std::span<char> out, int64_t amount, std::string_view code, int fractionShown, bool mark);

// Reads an amount typed as digits with at most one '.' ("4.5", "4.50", "25000", ".5") into minor units: "4.5" in USD
// is 450. False when empty, not a number, more fraction digits than the currency has, or outside 1..kMaxAmount.
// No thousands separators, no sign, no exponent (a number input's own text).
bool parseAmount(std::string_view text, std::string_view code, int64_t& minor);

// {"code":"USD","symbol":"$","after":false,"space":false,"thousands":",","decimal":".","decimals":2}: how a screen
// that cannot read the table (the web page) formats an amount of `code`. A currency not in the table gets its code
// as the symbol, no separators and 0 decimals.
std::string currencyJson(std::string_view code);

}  // namespace expenses
