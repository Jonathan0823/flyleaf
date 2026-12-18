#include "ExpenseRules.h"

#include <Memory.h>

#include <algorithm>
#include <array>
#include <cstring>
#include <iterator>
#include <numeric>

#include "records/JsonLine.h"
#include "records/Record.h"
#include "records/RecordId.h"
#include "tasks/TaskRules.h"

namespace expenses {

Expense withoutText(const Expense& e) {
  Expense plain;
  std::memcpy(plain.id, e.id, sizeof(plain.id));
  plain.amount = e.amount;
  std::memcpy(plain.cur, e.cur, sizeof(plain.cur));
  plain.at = e.at;
  plain.day = e.day;
  plain.created = e.created;
  plain.updated = e.updated;
  plain.version = e.version;
  plain.rev = e.rev;
  return plain;
}

bool amountValid(int64_t amount) { return amount >= kMinAmount && amount <= kMaxAmount; }

namespace {
std::string trimmedCut(std::string_view text, size_t maxBytes) {
  while (!text.empty() && (text.front() == ' ' || text.front() == '\t')) text.remove_prefix(1);
  while (!text.empty() && (text.back() == ' ' || text.back() == '\t')) text.remove_suffix(1);
  std::string cut = records::truncateUtf8(text, maxBytes);
  while (!cut.empty() && cut.back() == ' ') cut.pop_back();
  return cut;
}
}  // namespace

std::string cleanCategory(std::string_view name) { return trimmedCut(name, kMaxCategoryBytes); }
std::string cleanNote(std::string_view note) { return trimmedCut(note, kMaxNoteBytes); }

DayCheck checkDay(int64_t day, int64_t today) {
  if (day > today) return DayCheck::Future;
  int year, month, dom;
  tasks::civilOfDay(today, year, month, dom);
  const int64_t oldest = tasks::dayOfCivil(year - 1, month, std::min(dom, tasks::monthLength(year - 1, month)));
  return day < oldest ? DayCheck::TooOld : DayCheck::Ok;
}

std::string newExpenseLine(std::string_view id, int64_t now, int64_t amount, std::string_view category,
                           std::string_view note, int64_t at, int64_t day, std::string_view currency) {
  if (!currencyCodeValid(currency)) currency = kDefaultCurrency;
  records::Header h;
  h.id = std::string(id);
  h.type = kType;
  h.version = kSchemaVersion;
  h.created = now;
  h.updated = now;
  records::LineWriter w = records::newRecordWriter(h);
  w.num("rev", 1).num("amount", amount).str("cur", currency).str("cat", category);
  if (!note.empty()) w.str("note", note);
  w.num("at", at).str("day", tasks::formatDay(day));
  return w.finish();
}

bool parseExpense(std::string_view line, Expense& out, bool* outOfMemory) {
  if (outOfMemory) *outOfMemory = false;
  records::Header h;
  if (!records::parseHeader(line, h) || h.type != kType || h.id.size() != records::kIdLength) return false;
  int64_t amount = 0, at = 0;
  std::string cat, note, dayText;
  Expense e;
  if (!records::fieldInt(line, "amount", amount) || !amountValid(amount)) return false;
  if (!records::fieldString(line, "cat", cat) || !records::fieldInt(line, "at", at)) return false;
  if (!records::fieldString(line, "day", dayText) || !tasks::parseDay(dayText, e.day)) return false;
  records::fieldString(line, "note", note);
  std::string cur;
  if (records::fieldString(line, "cur", cur) && currencyCodeValid(cur)) {
    std::memcpy(e.cur, cur.data(), cur.size());
    e.cur[cur.size()] = '\0';
  }
  if (!records::assignChecked(e.category, cat) || !records::assignChecked(e.note, note)) {
    if (outOfMemory) *outOfMemory = true;
    return false;
  }
  std::copy(h.id.begin(), h.id.end(), e.id);
  e.amount = amount;
  e.at = at;
  e.created = h.created;
  e.updated = h.updated;
  e.version = h.version;
  int64_t rev = 1;
  if (records::fieldInt(line, "rev", rev) && rev >= 1 && rev < 0x7FFFFFFF) e.rev = static_cast<uint32_t>(rev);
  out = std::move(e);
  return true;
}

std::vector<std::string> recentNotes(std::span<const Expense> expenses, std::string_view category, size_t limit) {
  // One pass keeping only the best `limit` distinct notes in a fixed array, so picking them allocates nothing.
  const auto newer = [](const Expense* a, const Expense* b) {
    return a->day != b->day ? a->day > b->day : a->at > b->at;
  };
  limit = std::min(limit, kMaxRecentNotes);
  if (limit == 0) return {};
  std::array<const Expense*, kMaxRecentNotes> picked{};
  size_t count = 0;
  for (const Expense& e : expenses) {
    if (e.note.empty() || std::string_view(e.category.c_str()) != category) continue;
    const std::string_view note(e.note.c_str());
    const auto begin = picked.begin();
    const auto same = std::find_if(begin, begin + count,
                                   [note](const Expense* p) { return std::string_view(p->note.c_str()) == note; });
    if (same != begin + count) {
      if (!newer(&e, *same)) continue;
      std::move(same + 1, begin + count, same);  // re-ranked below with its newer Day / save time
      --count;
    }
    const auto at = std::find_if(begin, begin + count, [&](const Expense* p) { return newer(&e, p); });
    if (count >= limit && at == begin + count) continue;
    if (count < limit) ++count;  // else the last one drops off
    std::move_backward(at, begin + count - 1, begin + count);
    *at = &e;
  }
  // The copies are probed first: with exceptions disabled a failed allocation would abort instead of returning.
  const size_t bytes = std::accumulate(picked.begin(), picked.begin() + count, count * sizeof(std::string),
                                       [](const size_t sum, const Expense* p) { return sum + p->note.size() + 1; });
  if (!makeUniqueNoThrow<char[]>(bytes)) return {};
  std::vector<std::string> notes;
  notes.reserve(count);
  std::transform(picked.begin(), picked.begin() + count, std::back_inserter(notes),
                 [](const Expense* p) { return std::string(p->note.c_str()); });
  return notes;
}

int64_t monthTotal(std::span<const Expense> expenses, std::string_view currency) {
  return std::accumulate(expenses.begin(), expenses.end(), int64_t{0}, [currency](int64_t sum, const Expense& e) {
    return currencyOf(e) == currency ? sum + e.amount : sum;
  });
}

int64_t dayTotal(std::span<const Expense> expenses, int64_t day, std::string_view currency) {
  return std::accumulate(expenses.begin(), expenses.end(), int64_t{0}, [day, currency](int64_t sum, const Expense& e) {
    return e.day == day && currencyOf(e) == currency ? sum + e.amount : sum;
  });
}

int countOtherCurrency(std::span<const Expense> expenses, std::string_view currency) {
  return static_cast<int>(std::count_if(expenses.begin(), expenses.end(),
                                        [currency](const Expense& e) { return currencyOf(e) != currency; }));
}

}  // namespace expenses
