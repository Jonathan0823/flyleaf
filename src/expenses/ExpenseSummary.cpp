#include "ExpenseSummary.h"

#include <algorithm>
#include <cstring>
#include <string_view>

#include "tasks/TaskRules.h"

namespace expenses {

namespace {
bool inMonth(const Expense& e, const int64_t firstDay, const int length) {
  const int64_t offset = e.day - firstDay;
  return offset >= 0 && offset < length;
}
}  // namespace

bool categoryTotals(std::span<const Expense> items, const int64_t firstDay, const int length, CategoryTotals& out,
                    const std::string_view currency) {
  out.clear();
  for (const Expense& e : items) {
    if (!inMonth(e, firstDay, length) || currencyOf(e) != currency) continue;
    const std::string_view name(e.category.data(), std::min(e.category.size(), kMaxCategoryBytes));
    auto it =
        std::find_if(out.begin(), out.end(), [&](const CategoryTotal& c) { return std::string_view(c.name) == name; });
    if (it != out.end()) {
      it->amount += e.amount;
      continue;
    }
    if (!records::reserveOneMore(out)) {
      out.clear();
      return false;
    }
    CategoryTotal total;
    memcpy(total.name, name.data(), name.size());
    total.amount = e.amount;
    out.push_back(total);
  }
  std::sort(out.begin(), out.end(), [](const CategoryTotal& a, const CategoryTotal& b) {
    if (a.amount != b.amount) return a.amount > b.amount;
    return strcmp(a.name, b.name) < 0;
  });
  return true;
}

int countIn(std::span<const Expense> items, const int64_t firstDay, const int length) {
  return static_cast<int>(
      std::count_if(items.begin(), items.end(), [&](const Expense& e) { return inMonth(e, firstDay, length); }));
}

int countOtherIn(std::span<const Expense> items, const int64_t firstDay, const int length,
                 const std::string_view currency) {
  return static_cast<int>(std::count_if(items.begin(), items.end(), [&](const Expense& e) {
    return inMonth(e, firstDay, length) && currencyOf(e) != currency;
  }));
}

int daysElapsed(const int year, const int month, const int64_t today) {
  int nowYear = 0, nowMonth = 0, dom = 0;
  tasks::civilOfDay(today, nowYear, nowMonth, dom);
  const int shown = year * 12 + month;
  const int now = nowYear * 12 + nowMonth;
  if (shown > now) return 0;
  return shown == now ? dom : tasks::monthLength(year, month);
}

int64_t perDay(const int64_t total, const int days) { return days <= 0 ? 0 : total / days; }

int64_t percentOfLast(const int64_t total, const int64_t lastTotal) {
  if (lastTotal <= 0) return -1;
  return (total * 100 + lastTotal / 2) / lastTotal;
}

int sharePercent(const int64_t part, const int64_t whole) {
  if (whole <= 0) return 0;
  return static_cast<int>((part * 100 + whole / 2) / whole);
}

int categoryPageRows(const int count, const int fit) {
  if (count <= fit) return std::max(count, 1);
  return std::max(fit - 1, 1);
}

int categoryPageStart(const int first, const int count, const int rows, const int delta) {
  if (count <= 0 || rows <= 0 || count <= rows) return 0;
  const int pages = (count + rows - 1) / rows;
  const int page = (std::clamp(first, 0, count - 1) / rows + delta % pages + pages) % pages;
  return page * rows;
}

CategoryFold foldCategories(const CategoryTotals& totals, const int fit, const bool expanded) {
  CategoryFold fold;
  const int count = static_cast<int>(totals.size());
  if (count == 0 || fit <= 0) return fold;
  if (expanded || count <= fit) {
    fold.shown = count;
    return fold;
  }
  fold.shown = std::max(fit - 1, 0);  // fit 1: only the fold row
  fold.foldedCount = count - fold.shown;
  for (int i = fold.shown; i < count; ++i) fold.foldedAmount += totals[static_cast<size_t>(i)].amount;
  return fold;
}

ExpandedStep expandedStep(const int count, const int fitBesideCards, const int fitFull) {
  if (count <= fitBesideCards || count <= 0) return ExpandedStep::CardsKept;
  if (count <= fitFull) return ExpandedStep::CardsHidden;
  return ExpandedStep::Paged;
}

int dayBarHeight(const int64_t value, const int64_t biggest, const int maxHeight) {
  if (value <= 0 || biggest <= 0 || maxHeight <= 0) return 0;
  if (value >= biggest) return maxHeight;
  return static_cast<int>(value * maxHeight / biggest);
}

int dayColumnStart(const int index, const int days, const int width) {
  if (days <= 0 || width <= 0) return 0;
  return static_cast<int>(static_cast<int64_t>(index) * width / days);
}

}  // namespace expenses
