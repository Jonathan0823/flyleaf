#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "records/EditableStore.h"

// The Expense Categories (GLOSSARY.md: Category), /.flyleaf/expense-categories.jsonl. When the file is missing it
// is created once with Food, Transport, Shopping, Bills, Health, Fun and Other. At most 12, so the device grid fits
// 3x4; Other is always last, always shown (even when its record is gone) and can't be renamed or deleted. The device
// only reads them; the web page edits them (add, rename, delete, reorder). An edit never touches saved Expenses:
// they keep the Category name they were saved with. Pure: file access is a RecordIo.
//
//   {"id","t":"expcat","v":1,"c","u"[,"del"],"name":"Food"[,"o":3]}
// "o" is the place in the list, set by an add or a reorder. A record without one sits at its place in the file.
namespace expenses {

constexpr char kCategoriesPath[] = "/.flyleaf/expense-categories.jsonl";
constexpr char kCategoryType[] = "expcat";
constexpr uint32_t kCategorySchemaVersion = 1;
constexpr size_t kMaxCategories = 12;
constexpr char kOtherCategory[] = "Other";

class CategoryList {
 public:
  using Names = std::vector<records::PsramString, records::PsramAllocator<records::PsramString>>;

  enum class Result {
    Ok,
    BadName,      // empty, over 24 bytes or with control characters
    Duplicate,    // another Category has that name (ignoring ASCII case)
    Cap,          // 12 Categories, Other included
    NotFound,
    OtherLocked,  // Other can't be renamed or deleted
    BadOrder,     // not every Category except Other, once each
    NoClock,
    NewerSchema,
    TooLarge,
    IoError,
    OutOfMemory
  };

  explicit CategoryList(records::RecordIo& io, const char* path = kCategoriesPath);

  // Reads the file, seeding it first when it is missing. `now` and `random` (30 bits) only make the ids of a seed.
  // False when the file can't be read or written, or PSRAM ran out (the list is empty then).
  bool load(int64_t now, uint32_t random);

  // The live Categories' names in file order, Other moved last.
  const Names& names() const { return list; }
  // The ids, parallel to names(). Empty for Other when its record is missing (it is shown all the same).
  const Names& ids() const { return idList; }

  // Edits save at once (one temp file and a rename) and refresh names(). All need a set clock. `random` is 30 bits.
  Result add(int64_t now, uint32_t random, std::string_view name);
  Result rename(int64_t now, std::string_view id, std::string_view name);
  Result remove(int64_t now, std::string_view id);
  // `order`: the ids of every Category except Other, in the new order. One save.
  Result reorder(int64_t now, const std::vector<std::string>& order);
 private:
  bool seed(int64_t now, uint32_t random);
  bool fill();

  struct Row {
    int64_t key;  // "o", else the place in the file
    std::string id;
    std::string name;
  };
  // The live Categories except Other, in list order. Other's record id goes to `otherId`.
  bool collect(std::vector<Row>& rows, std::string& otherId) const;
  bool nameTaken(std::string_view name, std::string_view exceptId) const;

  records::EditableStore store;
  records::RecordIo& io;
  const char* path;
  Names list;
  Names idList;
};

}  // namespace expenses
