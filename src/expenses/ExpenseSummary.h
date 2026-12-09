#pragma once

#include <cstdint>
#include <span>
#include <vector>

#include "ExpenseRules.h"
#include "records/PsramAllocator.h"

// What the Expenses Summary screen (#101) needs from a month's Expenses, kept apart from drawing so it is
// host-tested in test/expenses: Category sums, the Days elapsed, the per-day average, the comparison with last
// month and the Category shares. Pure: no firmware headers.
namespace expenses {

// One Category's spend in a month. The name is a copy (a Category is at most 24 bytes), so the sums outlive a
// reload of the Expenses.
struct CategoryTotal {
  char name[kMaxCategoryBytes + 1] = {};
  int64_t amount = 0;
};
using CategoryTotals = std::vector<CategoryTotal, records::PsramAllocator<CategoryTotal>>;

// The Expenses of the month starting at `firstDay` and `length` Days long, summed per Category (others are
// ignored), biggest amount first, equal amounts by name. False when PSRAM ran out: `out` is empty then. Rooms for
// a new Category are reserved after a probe, so a failed allocation never reaches the container.
bool categoryTotals(std::span<const Expense> items, int64_t firstDay, int length, CategoryTotals& out);

// How many Expenses fall in that month.
int countIn(std::span<const Expense> items, int64_t firstDay, int length);

// The Days the per-day average is taken over: up to `today` in its own month, the whole month before it, 0 after.
int daysElapsed(int year, int month, int64_t today);

// Total per Day elapsed, rounded down; 0 when no Day has elapsed.
int64_t perDay(int64_t total, int days);

// The month's total as a percentage of last month's (rounded); -1 when last month has no Expenses.
int percentOfLast(int64_t total, int64_t lastTotal);

// A Category's share of the month, rounded; 0 when the total is 0.
int sharePercent(int64_t part, int64_t whole);

// Height in pixels of a bar on the Each Day chart (#102): `value` on a scale whose tallest bar (`biggest`) is
// `maxHeight` tall. Rounded down, never above maxHeight; 0 for no spend or an empty scale (no divide by zero).
// The average line uses the same scale.
int dayBarHeight(int64_t value, int64_t biggest, int maxHeight);

// Left edge of the `index`-th Day column (0-based) of a chart `days` columns long and `width` pixels wide.
// `index` == `days` gives the right edge, so the columns fill the width exactly.
int dayColumnStart(int index, int days, int width);

}  // namespace expenses
