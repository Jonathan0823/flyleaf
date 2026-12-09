#include "CategoryList.h"

#include <algorithm>
#include <string>

#include "records/JsonLine.h"
#include "records/RecordId.h"

namespace expenses {

namespace {
constexpr const char* kSeed[] = {"Food", "Transport", "Shopping", "Bills", "Health", "Fun", kOtherCategory};
}

CategoryList::CategoryList(records::RecordIo& io, const char* path)
    : store(io, path, kCategorySchemaVersion, kMaxCategories), io(io), path(path) {}

bool CategoryList::seed(int64_t now, uint32_t random) {
  std::vector<std::string> lines;
  uint32_t n = 0;
  for (const char* name : kSeed) {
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
  if (!store.load()) return false;
  size_t size = 0;
  if (io.fileSize(path, size) == records::RecordIo::ReadResult::Missing && store.entries().empty()) {
    if (!seed(now, random)) return false;
  }
  return fill();
}

bool CategoryList::fill() {
  list.clear();
  const records::PsramString other(kOtherCategory);
  bool hasOther = false;
  for (const auto& e : store.entries()) {
    if (e.header.isDeleted() || e.header.type != kCategoryType) continue;
    std::string name;
    if (!records::fieldString(e.line, "name", name) || name.empty()) continue;
    if (name == kOtherCategory) {
      hasOther = true;
      continue;
    }
    records::PsramString copy;
    if (!records::reserveOneMore(list) || !records::assignChecked(copy, name)) {
      list.clear();
      return false;
    }
    list.push_back(std::move(copy));
  }
  if (hasOther) {
    if (!records::reserveOneMore(list)) {
      list.clear();
      return false;
    }
    list.push_back(other);
  }
  return true;
}

}  // namespace expenses
