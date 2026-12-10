#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "records/EditableStore.h"

// The Expense Categories (GLOSSARY.md: Category), /.flyleaf/expense-categories.jsonl, seeded once when the file is
// missing. At most 12 (the 3x4 device grid); Other is always last and can't be renamed or deleted. The device adds (the Category step's
// "+ Add"), renames and removes them (long-press a tile); reordering stays on the web page. Saved Expenses keep the name they were saved with. Pure: file access is a RecordIo.
//
//   {"id","t":"expcat","v":1,"c","u"[,"del"],"name":"Food"[,"o":3]}   "o": place in the list, else file order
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
    BadName,    // empty, over 24 bytes or with control characters
    Duplicate,  // another Category has that name (ignoring ASCII case)
    Cap,        // 12 Categories, Other included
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

  // Reads the file, seeding it first when it is missing. `now` and `random` (30 bits) only make the seed's ids.
  // False on a read or write error or out of PSRAM (the list is empty then).
  bool load(int64_t now, uint32_t random);

  // The live Categories' names in file order, Other moved last.
  const Names& names() const { return list; }
  // The ids, parallel to names(). Empty for Other when its record is missing (it is shown all the same).
  const Names& ids() const { return idList; }

  // Edits save at once and refresh names(). All need a set clock. `random` is 30 bits; add() takes the next ones
  // when its id already exists.
  Result add(int64_t now, uint32_t random, std::string_view name);
  Result rename(int64_t now, std::string_view id, std::string_view name);
  Result remove(int64_t now, std::string_view id);
  // `order`: the ids of every Category except Other, in the new order. One save.
  // add(), except that a name already in the list (ASCII case ignored, Other included) is not an error: Ok, with
  // `chosen` set to that Category as it is spelled in the list. On a new name `chosen` is the saved name.
  Result addOrFind(int64_t now, uint32_t random, std::string_view name, std::string& chosen);
  Result reorder(int64_t now, const std::vector<std::string>& order);

 private:
  bool seed(int64_t now, uint32_t random);
  bool fill();
  bool prepare();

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
