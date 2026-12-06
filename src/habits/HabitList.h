#pragma once

#include <cstdint>
#include <string>

#include "HabitRules.h"
#include "records/EditableStore.h"

// The Habits file (/.flyleaf/habits.jsonl) as the screens and the web API use it: load once, then add /
// edit / delete, each saved at once through EditableStore (temp file + rename). At most kMaxHabits (20)
// live Habits. Pure: the file access is a RecordIo.
namespace habits {

constexpr char kHabitsPath[] = "/.flyleaf/habits.jsonl";

class HabitList {
 public:
  enum class Result {
    Ok,
    BadTitle,    // empty after trimming
    BadLink,     // a Linked Habit needs 1..600 minutes or 1..20 Focus Sessions
    CapReached,  // 20 Habits: show a message, nothing changed
    NotFound,
    NewerSchema,  // written by newer firmware: shown, never overwritten
    TooLarge,
    IoError,
    OutOfMemory,  // PSRAM ran out: the list is closed, reopen the screen
  };

  explicit HabitList(records::RecordIo& io, const char* path = kHabitsPath);

  // False when the file can't be read (the list is then empty and edits are refused).
  bool load();
  bool loaded() const { return isLoaded; }

  // Live Habits in file order (oldest first). Valid until the next change.
  const HabitVec& habits() const { return cache; }
  const Habit* find(std::string_view id) const;

  // True only when the Habits file was read or written this boot and no Habit has a link: a session end can
  // then skip the SD card. Unknown (never loaded, a failed load) answers false.
  static bool knownNoLinked() { return linkedState == LinkedState::None; }
  static void forgetLinkedState() { linkedState = LinkedState::Unknown; }

  // `now` is UTC epoch seconds and may be 0 when the clock was never set.
  Result add(std::string_view title, Link link, uint32_t amount, int64_t now, uint32_t random,
             std::string* newId = nullptr);
  // Several edits in one write. `stamp` is the new updated time. Nothing changes unless the result is Ok.
  Result update(const std::string& id, const HabitEdit& edit, int64_t stamp);
  // Stores the best streak (no write when it is already that value).
  Result setBest(const std::string& id, uint32_t best, int64_t now);
  Result remove(const std::string& id, int64_t now);

 private:
  static Result fromStore(records::EditableStore::Result r);
  Result closeAfterOom();
  bool rebuildCache();
  bool fillCache();
  Result replaceLine(const std::string& line);

  enum class LinkedState : uint8_t { Unknown, None, Some };
  static inline LinkedState linkedState = LinkedState::Unknown;  // of the default Habits file only

  records::EditableStore store;
  bool isDefaultFile;
  HabitVec cache;
  bool isLoaded = false;
};

}  // namespace habits
