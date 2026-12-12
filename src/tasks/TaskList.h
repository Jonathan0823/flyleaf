#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "TaskRules.h"
#include "records/EditableStore.h"
#include "records/RecordList.h"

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
    NoClock,      // a recurring Task needs a valid clock to roll forward ("Set the clock first")
    NewerSchema,  // written by newer firmware: shown, never overwritten
    TooLarge,     // the file or a line is over its limit
    IoError,
    OutOfMemory,    // PSRAM ran out: the list is closed, reopen the screen
    DueOutOfRange,  // the rolled due date would pass 9999-12-31: nothing changed
  };

  explicit TaskList(records::RecordIo& io, const char* path = kTasksPath);

  // False when the file can't be read (the list is then empty and edits are refused).
  bool load();
  bool loaded() const { return list.loaded(); }

  // Live (not deleted) Tasks in file order. Valid until the next change.
  const TaskVec& tasks() const { return list.items(); }
  size_t openCount() const { return tasks::openCount(list.items()); }
  const Task* find(std::string_view id) const { return list.find(id); }

  // `random` is 30 bits from the hardware RNG. `now` is UTC epoch seconds, which may be 0 or
  // wrong when the clock was never set: Tasks can still be edited then. The new id goes to
  // `newId` when given.
  Result add(std::string_view title, bool hasDue, int64_t due, bool pinned, int64_t now, uint32_t random,
             std::string* newId = nullptr, const RepeatRule& rep = RepeatRule{}, const DayContext& ctx = DayContext{});
  // A rule is written in the same single write; without a due date it takes the first occurrence on or after
  // ctx.today (NoClock when ctx is not valid).
  // Ticking or un-ticking. Un-ticking counts as opening a Task, so it can hit the cap too.
  Result setDone(const std::string& id, bool done, int64_t now);
  Result setPinned(const std::string& id, bool pinned, int64_t now);
  Result setDue(const std::string& id, bool hasDue, int64_t due, int64_t now);
  Result remove(const std::string& id, int64_t now);
  // Applies several edits in one write (title, due, pinned, done). `stamp` is the new updated time.
  // Ticking a Task open again can hit the cap like setDone. Nothing changes unless the result is Ok.
  // `ctx` is needed for rules: a rule on a Task without a due date takes the first occurrence on or after today,
  // and `done` on a recurring Task rolls it forward like tick(). Both return NoClock when ctx is not valid.
  Result update(const std::string& id, const TaskEdit& edit, int64_t stamp, const DayContext& ctx = DayContext{});
  // The one tick: a plain Task is marked done (as setDone), a recurring one gets its next due date, its pin cleared
  // and "dt" set to ctx.now, and stays open. `newDue` is set to the rolled Day when a recurring Task rolled, and is
  // otherwise empty. NoClock when recurring and !ctx.valid.
  Result tick(const std::string& id, const DayContext& ctx, std::optional<int64_t>* newDue = nullptr);
  // Undoes today's tick of a recurring Task (tasks::tickedToday): its due date and pin go back to what they were
  // before the tick. NotFound when there is no such tick to undo (another Day, or the Task was edited since).
  Result untick(const std::string& id, const DayContext& ctx);

 private:
  static Result fromStore(records::EditableStore::Result r) { return records::listResult(r, Result::CapReached); }
  Result replaceLine(const std::string& line) { return fromStore(list.replace(line)); }

  records::RecordList<Task> list;
};

}  // namespace tasks
