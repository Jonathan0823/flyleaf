#pragma once

#include <cstdint>
#include <vector>

#include "records/EditableStore.h"

// The Expense Categories (GLOSSARY.md: Category), /.flyleaf/expense-categories.jsonl. When the file is missing it
// is created once with Food, Transport, Shopping, Bills, Health, Fun and Other. At most 12, so the device grid fits
// 3x4; Other is always last. The device only reads them (the web page edits them). Pure: file access is a RecordIo.
//
//   {"id","t":"expcat","v":1,"c","u"[,"del"],"name":"Food"}
namespace expenses {

constexpr char kCategoriesPath[] = "/.flyleaf/expense-categories.jsonl";
constexpr char kCategoryType[] = "expcat";
constexpr uint32_t kCategorySchemaVersion = 1;
constexpr size_t kMaxCategories = 12;
constexpr char kOtherCategory[] = "Other";

class CategoryList {
 public:
  using Names = std::vector<records::PsramString, records::PsramAllocator<records::PsramString>>;

  explicit CategoryList(records::RecordIo& io, const char* path = kCategoriesPath);

  // Reads the file, seeding it first when it is missing. `now` and `random` (30 bits) only make the ids of a seed.
  // False when the file can't be read or written, or PSRAM ran out (the list is empty then).
  bool load(int64_t now, uint32_t random);

  // The live Categories' names in file order, Other moved last.
  const Names& names() const { return list; }

 private:
  bool seed(int64_t now, uint32_t random);
  bool fill();

  records::EditableStore store;
  records::RecordIo& io;
  const char* path;
  Names list;
};

}  // namespace expenses
