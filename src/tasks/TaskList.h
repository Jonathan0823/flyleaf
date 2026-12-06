#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "TaskRules.h"
#include "records/EditableStore.h"

// The Tasks file (/.flyleaf/tasks.jsonl) as the screen and the web API use it: load once,
// then add / tick / pin / delete, each saved at once through EditableStore (temp file +
// rename, so a cut write keeps the previous version). Pure: the file access is a RecordIo.
namespace tasks {

constexpr char kTasksPath[] = "/.flyleaf/tasks.jsonl";

class TaskList {
 public:
  enum class Result {
    Ok,
    BadTitle,    // empty after trimming
    CapReached,  // 500 open Tasks: show a message, nothing changed
    NotFound,
    NewerSchema,  // written by newer firmware: shown, never overwritten
    TooLarge,     // the file or a line is over its limit
    IoError,
  };

  explicit TaskList(records::RecordIo& io, const char* path = kTasksPath);

  // False when the file can't be read (the list is then empty and edits are refused).
  bool load();
  bool loaded() const { return isLoaded; }

  // Live (not deleted) Tasks in file order. Valid until the next change.
  const std::vector<Task>& tasks() const { return cache; }
  size_t openCount() const { return tasks::openCount(cache); }
  const Task* find(const std::string& id) const;

  // `random` is 30 bits from the hardware RNG. `now` is UTC epoch seconds, which may be 0 or
  // wrong when the clock was never set: Tasks can still be edited then. The new id goes to
  // `newId` when given.
  Result add(std::string_view title, bool hasDue, int64_t due, bool pinned, int64_t now, uint32_t random,
             std::string* newId = nullptr);
  // Ticking or un-ticking. Un-ticking counts as opening a Task, so it can hit the cap too.
  Result setDone(const std::string& id, bool done, int64_t now);
  Result setPinned(const std::string& id, bool pinned, int64_t now);
  Result setDue(const std::string& id, bool hasDue, int64_t due, int64_t now);
  Result remove(const std::string& id, int64_t now);

 private:
  static Result fromStore(records::EditableStore::Result r);
  void rebuildCache();
  Result replaceLine(const std::string& line);

  records::EditableStore store;
  std::vector<Task> cache;
  bool isLoaded = false;
};

}  // namespace tasks
