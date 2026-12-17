#pragma once

#include <array>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>

#include "ExpenseRules.h"

// What the Expenses calendar (#100) needs from a month's Expenses, kept apart from drawing so it is host-tested in
// test/expenses: per-Day totals, the shading level of a Day, the short amount printed in a cell, and the Day /
// month selection rules. Pure: no firmware headers.
namespace expenses {

// Spend of each Day of one month, in fixed storage (31 Days): building it allocates nothing, so it cannot fail.
// Hold it as a member, not a local (about 260 bytes).
class MonthSpend {
 public:
  // Totals the Expenses that fall in the month starting at `firstDay` and `length` Days long; others are ignored.
  // Only Expenses saved in `currency` count (never added across currencies); others() counts the ones left out.
  void build(std::span<const Expense> items, int64_t firstDay, int length,
             std::string_view currency = kDefaultCurrency);

  int64_t on(int dayOfMonth) const;  // 0 for a Day outside 1..length
  int64_t biggest() const { return biggest_; }
  // Day of the month with the most spend (the earlier on a tie); 0 = none.
  int biggestDay() const { return biggestDay_; }
  int64_t total() const { return total_; }
  // Expenses in the month saved in another currency: not in any Day or in total() ("+N in other currencies").
  int others() const { return others_; }

 private:
  std::array<int64_t, 31> days_{};
  int length_ = 0;
  int64_t biggest_ = 0;
  int biggestDay_ = 0;
  int64_t total_ = 0;
  int others_ = 0;
};

// How dark a Day is drawn: 0 white (no spend), 1 light dither, 2 checker, 3 solid black. Relative to the month's
// biggest Day: below about a third is 1, below about two thirds is 2, the rest 3.
int shadeLevel(int64_t spend, int64_t biggest);

// The amount in a calendar cell, in whole major units (`decimals` = the currency's, see currencyDecimals; 2 turns
// 123456 cents into 1234): "999", "49k" (thousands, cut), "1.2M" (millions, one decimal). Empty for 0; a non-zero
// amount below one major unit is "<1".
std::string shortAmount(int64_t amount, int decimals = 0);

// shortAmount in whole millions ("1M" for 1,200,000; rounded half up) for cells too narrow for "1.2M". Below a
// million it equals shortAmount. Written NUL-terminated into `out` (no allocation: it runs while drawing).
void compactAmount(int64_t amount, std::span<char> out, int decimals = 0);

// The Day one step from `selected` (delta -1 or +1), crossing months. Stays put at the first Day of 1970 and at
// `today` (a future Day cannot be selected).
int64_t stepDay(int64_t selected, int delta, int64_t today);

// The Day selected after switching to a month: `today` in the current month, else its 1st.
int64_t dayForMonth(int year, int month, int64_t today);

// Moves the viewed month by `delta` months. False (unchanged) when that is after the current month of `today` or
// before 1970.
bool shiftViewedMonth(int& year, int& month, int delta, int64_t today);

}  // namespace expenses
