#include "CategoryList.h"

#include <algorithm>
#include <cctype>
#include <string>

#include "ExpenseRules.h"
#include "records/JsonLine.h"
#include "records/RecordId.h"
#include "records/RecordList.h"

namespace expenses {

namespace {
using Result = CategoryList::Result;

constexpr uint32_t kIdAttempts = 8;
constexpr uint32_t kRandomMask = 0x3FFFFFFFu;  // the 30 bits makeId takes

Result fromStore(records::EditableStore::Result r) { return records::listResult(r, Result::Cap); }

bool isSpace(char c) { return std::isspace(static_cast<unsigned char>(c)) != 0; }

std::string_view trim(std::string_view s) {
  while (!s.empty() && isSpace(s.front())) s.remove_prefix(1);
  while (!s.empty() && isSpace(s.back())) s.remove_suffix(1);
  return s;
}

// The name to save: trimmed, 1 to 24 bytes (never cut), no control characters. Empty when not allowed.
std::string cleanName(std::string_view raw) {
  const std::string_view t = trim(raw);
  if (t.empty() || t.size() > kMaxCategoryBytes) return {};
  for (const char ch : t) {
    const auto b = static_cast<unsigned char>(ch);
    if (b < 0x20 || b == 0x7F) return {};
  }
  return std::string(t);
}

bool sameName(std::string_view a, std::string_view b) {
  if (a.size() != b.size()) return false;
  for (size_t i = 0; i < a.size(); ++i) {
    char x = a[i], y = b[i];
    if (x >= 'A' && x <= 'Z') x = static_cast<char>(x - 'A' + 'a');
    if (y >= 'A' && y <= 'Z') y = static_cast<char>(y - 'A' + 'a');
    if (x != y) return false;
  }
  return true;
}
}  // namespace

bool CategoryList::isBlank(std::string_view text) { return trim(text).empty(); }

bool CategoryList::isOther(size_t index) const {
  if (index >= list.size()) return true;
  return index + 1 == list.size();  // fill() always puts Other last
}

CategoryList::CategoryList(records::RecordIo& io, const char* path)
    : store(io, path, kCategorySchemaVersion, kMaxCategories),
      io(io),
      path(path),
      seedNames{"Food", "Transport", "Shopping", "Bills", "Health", "Fun"},
      otherLabel(kOtherCategory) {}

void CategoryList::setLabels(const char* const (&seedLabels)[kSeedCount], const char* other) {
  // A translation that breaks the name rules add() enforces (1 to 24 bytes, no control characters) keeps English.
  for (size_t i = 0; i < kSeedCount; ++i) {
    if (seedLabels[i] == nullptr) continue;
    std::string clean = cleanName(seedLabels[i]);
    if (!clean.empty()) seedNames[i] = std::move(clean);
  }
  if (other != nullptr) {
    std::string clean = cleanName(other);
    if (!clean.empty()) otherLabel = std::move(clean);
  }
}

bool CategoryList::seed(int64_t now, uint32_t random) {
  std::vector<std::string> lines;
  lines.reserve(kSeedCount + 1);
  uint32_t n = 0;
  std::vector<std::string> seedList(seedNames, seedNames + kSeedCount);
  seedList.push_back(kOtherCategory);  // Other is stored under its identifier whatever the language
  for (const std::string& name : seedList) {
    records::Header h;
    h.id = records::makeId(now * 1000, random + n++);
    h.type = kCategoryType;
    h.version = kCategorySchemaVersion;
    h.created = now;
    h.updated = now;
    lines.push_back(records::newRecordWriter(h).str("name", name).finish());
  }
  return store.putAll(lines) == records::EditableStore::Result::Ok;
}

bool CategoryList::load(int64_t now, uint32_t random) {
  list.clear();
  idList.clear();
  if (!store.load()) return false;
  size_t size = 0;
  if (io.fileSize(path, size) == records::RecordIo::ReadResult::Missing && store.entries().empty()) {
    if (!seed(now, random)) return false;
  }
  return fill();
}

bool CategoryList::collect(std::vector<Row>& rows, std::string& otherId) const {
  rows.clear();
  otherId.clear();
  rows.reserve(kMaxCategories + 1);
  int64_t place = 0;
  for (const auto& e : store.entries()) {
    ++place;
    if (e.header.isDeleted() || e.header.type != kCategoryType) continue;
    std::string name;
    if (!records::fieldString(e.line, "name", name) || name.empty()) continue;
    if (sameName(name, kOtherCategory)) {
      if (otherId.empty()) otherId = e.header.id;
      continue;
    }
    if (rows.size() >= kMaxCategories - 1) continue;  // over the cap: Other takes one slot, the rest is not shown
    int64_t key = place;
    records::fieldInt(e.line, "o", key);
    rows.push_back({key, e.header.id, std::move(name)});
  }
  std::stable_sort(rows.begin(), rows.end(), [](const Row& a, const Row& b) { return a.key < b.key; });
  return true;
}

bool CategoryList::fill() {
  list.clear();
  idList.clear();
  std::vector<Row> rows;
  std::string otherId;
  collect(rows, otherId);
  rows.push_back({0, otherId, otherLabel});
  if (!records::psram::canAllocate(2 * rows.size() * sizeof(records::PsramString))) return false;  // list + idList
  list.reserve(rows.size());
  idList.reserve(rows.size());
  for (const Row& r : rows) {
    records::PsramString name, id;
    if (!records::assignChecked(name, r.name) || !records::assignChecked(id, r.id)) {
      list.clear();
      idList.clear();
      return false;
    }
    list.push_back(std::move(name));
    idList.push_back(std::move(id));
  }
  return true;
}

// Room for the lists a save will refill, taken before the save so the save cannot be followed by a failure.
bool CategoryList::prepare() {
  const size_t rows = kMaxCategories + 1;
  if (!records::psram::canAllocate(2 * rows * sizeof(records::PsramString))) return false;
  list.reserve(rows);
  idList.reserve(rows);
  return true;
}

bool CategoryList::nameTaken(std::string_view name, std::string_view exceptId) const {
  if (sameName(name, kOtherCategory) || sameName(name, otherLabel)) return true;
  std::vector<Row> rows;
  std::string otherId;
  collect(rows, otherId);
  return std::any_of(rows.begin(), rows.end(),
                     [&](const Row& r) { return r.id != exceptId && sameName(r.name, name); });
}

CategoryList::Result CategoryList::add(int64_t now, uint32_t random, std::string_view name) {
  if (!records::clockIsSane(now)) return Result::NoClock;
  const std::string clean = cleanName(name);
  if (clean.empty()) return Result::BadName;
  if (nameTaken(clean, {})) return Result::Duplicate;
  std::vector<Row> rows;
  std::string otherId;
  collect(rows, otherId);
  if (rows.size() + 1 >= kMaxCategories) return Result::Cap;  // Other takes one of the 24
  records::Header h;
  for (uint32_t attempt = 0; attempt < kIdAttempts; ++attempt) {
    h.id = records::makeId(now * 1000, (random + attempt) & kRandomMask);
    if (store.find(h.id) == nullptr) break;
    h.id.clear();
  }
  if (h.id.empty()) return Result::IoError;
  h.type = kCategoryType;
  h.version = kCategorySchemaVersion;
  h.created = now;
  h.updated = now;
  const int64_t key = rows.empty() ? 1 : rows.back().key + 1;
  if (!prepare()) return Result::OutOfMemory;
  const Result r = fromStore(store.put(records::newRecordWriter(h).str("name", clean).num("o", key).finish()));
  if (r != Result::Ok) return r;
  // Saved: a refill that runs out of memory leaves the lists empty until the next load(), but the change stands.
  fill();
  return Result::Ok;
}

CategoryList::Result CategoryList::addOrFind(int64_t now, uint32_t random, std::string_view name, std::string& chosen) {
  const std::string clean = cleanName(name);
  if (clean.empty()) return Result::BadName;
  if (sameName(clean, kOtherCategory)) {  // the identifier, whatever label Other is shown under
    chosen = kOtherCategory;
    return Result::Ok;
  }
  const auto existing =
      std::find_if(list.begin(), list.end(), [&clean](const auto& n) { return sameName(n.c_str(), clean); });
  if (existing != list.end()) {
    const auto index = static_cast<size_t>(existing - list.begin());
    chosen = isOther(index) ? std::string(kOtherCategory) : std::string(existing->c_str());  // Expenses store "Other"
    return Result::Ok;
  }
  const Result r = add(now, random, clean);
  if (r == Result::Ok) chosen = clean;
  return r;
}

CategoryList::Result CategoryList::rename(int64_t now, std::string_view id, std::string_view name) {
  if (!records::clockIsSane(now)) return Result::NoClock;
  const records::EditableStore::Entry* e = store.find(std::string(id));
  if (e == nullptr || e->header.isDeleted() || e->header.type != kCategoryType) return Result::NotFound;
  std::string current;
  if (records::fieldString(e->line, "name", current) && sameName(current, kOtherCategory)) return Result::OtherLocked;
  const std::string clean = cleanName(name);
  if (clean.empty()) return Result::BadName;
  if (nameTaken(clean, id)) return Result::Duplicate;
  const std::string line =
      records::setFields(e->line, {{"u", std::to_string(now)}, {"name", records::quoteString(clean)}});
  if (line.empty() || line.size() > records::kMaxLineBytes) return Result::TooLarge;
  if (!prepare()) return Result::OutOfMemory;
  const Result r = fromStore(store.put(line));
  if (r != Result::Ok) return r;
  // Saved: a refill that runs out of memory leaves the lists empty until the next load(), but the change stands.
  fill();
  return Result::Ok;
}

CategoryList::Result CategoryList::remove(int64_t now, std::string_view id) {
  if (!records::clockIsSane(now)) return Result::NoClock;
  const records::EditableStore::Entry* e = store.find(std::string(id));
  if (e == nullptr || e->header.isDeleted() || e->header.type != kCategoryType) return Result::NotFound;
  std::string current;
  if (records::fieldString(e->line, "name", current) && sameName(current, kOtherCategory)) return Result::OtherLocked;
  if (!prepare()) return Result::OutOfMemory;
  const Result r = fromStore(store.markDeleted(std::string(id), now));
  if (r != Result::Ok) return r;
  // Saved: a refill that runs out of memory leaves the lists empty until the next load(), but the change stands.
  fill();
  return Result::Ok;
}

CategoryList::Result CategoryList::reorder(int64_t now, const std::vector<std::string>& order) {
  if (!records::clockIsSane(now)) return Result::NoClock;
  std::vector<Row> rows;
  std::string otherId;
  collect(rows, otherId);
  if (order.size() != rows.size()) return Result::BadOrder;
  std::vector<std::string> lines;
  for (size_t i = 0; i < order.size(); ++i) {
    const auto seen = order.begin() + static_cast<std::ptrdiff_t>(i);
    if (std::find(order.begin(), seen, order[i]) != seen) return Result::BadOrder;
    const bool known = std::any_of(rows.begin(), rows.end(), [&](const Row& r) { return r.id == order[i]; });
    const records::EditableStore::Entry* e = known ? store.find(order[i]) : nullptr;
    if (e == nullptr) return Result::BadOrder;
    const std::string line = records::setFields(e->line, {{"u", std::to_string(now)}, {"o", std::to_string(i + 1)}});
    if (line.empty() || line.size() > records::kMaxLineBytes) return Result::TooLarge;
    lines.push_back(line);
  }
  if (!prepare()) return Result::OutOfMemory;
  const Result r = fromStore(store.putAll(lines));
  if (r != Result::Ok) return r;
  // Saved: a refill that runs out of memory leaves the lists empty until the next load(), but the change stands.
  fill();
  return Result::Ok;
}

}  // namespace expenses
