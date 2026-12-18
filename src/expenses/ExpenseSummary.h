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
  char label[32] = {};  // "1.2M  34%", prepared when the month loads so a repaint formats nothing
};
using CategoryTotals = std::vector<CategoryTotal, records::PsramAllocator<CategoryTotal>>;

// The Expenses of the month starting at `firstDay` and `length` Days long, summed per Category (others are
// ignored), biggest amount first, equal amounts by name. False when PSRAM ran out: `out` is empty then. Rooms for
// a new Category are reserved after a probe, so a failed allocation never reaches the container.
// Only Expenses saved in `currency` are summed.
bool categoryTotals(std::span<const Expense> items, int64_t firstDay, int length, CategoryTotals& out,
                    std::string_view currency = kDefaultCurrency);

// How many Expenses fall in that month (any currency).
int countIn(std::span<const Expense> items, int64_t firstDay, int length);

// How many of them are saved in a currency other than `currency`.
int countOtherIn(std::span<const Expense> items, int64_t firstDay, int length,
                 std::string_view currency = kDefaultCurrency);

// The Days the per-day average is taken over: up to `today` in its own month, the whole month before it, 0 after.
int daysElapsed(int year, int month, int64_t today);

// Total per Day elapsed, rounded down; 0 when no Day has elapsed.
int64_t perDay(int64_t total, int days);

// The month's total as a percentage of last month's (rounded); -1 when last month has no Expenses. Wide: Rp 1 last
// month and Rp 30,000,000 now is 3,000,000,000.
int64_t percentOfLast(int64_t total, int64_t lastTotal);

// A Category's share of the month, rounded; 0 when the total is 0.
int sharePercent(int64_t part, int64_t whole);

// Category rows per page when `fit` rows fit: all `count` when they do, else one fewer (the last line is "+N more"),
// never below 1.
int categoryPageRows(int count, int fit);

// The first Category of the page `delta` pages from the one starting at `first` (pages of `rows` Categories out of
// `count`, in amount order), wrapping round at both ends; 0 when there is nothing to page.
int categoryPageStart(int first, int count, int rows, int delta);

// What collapsed By Category draws when only `fit` rows fit: the biggest `shown` Categories as rows and, when
// some are left, one more row for the `foldedCount` others summing to `foldedAmount`. Shown rows plus the fold
// always equal the month's total.
struct CategoryFold {
  int shown = 0;
  int foldedCount = 0;
  int64_t foldedAmount = 0;
};

// Everything fits (count <= fit) or `expanded`: all shown, nothing folded. Otherwise `fit - 1` rows (none when fit is
// 1) are shown and the rest fold. An empty month or a `fit` of 0 shows and folds nothing.
CategoryFold foldCategories(const CategoryTotals& totals, int fit, bool expanded);

// How expanded By Category makes room (the Each Day chart is already hidden): the cards stay while every Category
// fits beside them (`fitBesideCards` rows), else the cards go while every Category fits on the whole screen
// (`fitFull` rows), else the list pages. An empty month keeps the cards.
enum class ExpandedStep { CardsKept, CardsHidden, Paged };
ExpandedStep expandedStep(int count, int fitBesideCards, int fitFull);

// Height in pixels of a bar on the Each Day chart (#102): `value` on a scale whose tallest bar (`biggest`) is
// `maxHeight` tall. Rounded down, never above maxHeight; 0 for no spend or an empty scale (no divide by zero).
// The average line uses the same scale.
int dayBarHeight(int64_t value, int64_t biggest, int maxHeight);

// Left edge of the `index`-th Day column (0-based) of a chart `days` columns long and `width` pixels wide.
// `index` == `days` gives the right edge, so the columns fill the width exactly.
int dayColumnStart(int index, int days, int width);

}  // namespace expenses
