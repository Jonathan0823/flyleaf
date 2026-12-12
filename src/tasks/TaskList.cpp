#include "TaskList.h"

#include <algorithm>
#include <new>

#include "records/RecordId.h"

namespace tasks {

TaskList::TaskList(records::RecordIo& io, const char* path) : list(io, path, kSchemaVersion, 0, parseTask) {}

bool TaskList::load() { return list.load(); }

TaskList::Result TaskList::add(std::string_view title, bool hasDue, int64_t due, bool pinned, int64_t now,
                               uint32_t random, std::string* newId, const RepeatRule& rep, const DayContext& ctx) {
  if (!list.loaded()) return Result::IoError;
  const std::string clean = cleanTitle(title);
  if (clean.empty()) return Result::BadTitle;
  if (rep.active() && !hasDue) {
    if (!ctx.valid) return Result::NoClock;
    hasDue = true;
    due = firstOnOrAfter(rep, ctx.today);
  }
  if (!canOpenAnother(openCount())) return Result::CapReached;
  const std::string id = records::makeId(now > 0 ? now * 1000 : 0, random);
  const std::string line = newTaskLine(id, now, clean, hasDue, due, pinned, rep);
  const Result r = fromStore(list.put(line));
  if (r != Result::Ok) return r;
  if (newId) *newId = id;
  return Result::Ok;
}

TaskList::Result TaskList::setDone(const std::string& id, bool done, int64_t now) {
  if (!list.loaded()) return Result::IoError;
  const Task* t = find(id);
  const auto* e = list.entry(id);
  if (!t || !e) return Result::NotFound;
  if (e->header.version > kSchemaVersion) return Result::NewerSchema;
  if (t->done == done) return Result::Ok;
  if (!done && !canOpenAnother(openCount())) return Result::CapReached;
  return replaceLine(withDone(e->line, done, now, t->updated));
}

TaskList::Result TaskList::setPinned(const std::string& id, bool pinned, int64_t now) {
  if (!list.loaded()) return Result::IoError;
  const auto* e = list.entry(id);
  if (!e || e->header.isDeleted()) return Result::NotFound;
  if (e->header.version > kSchemaVersion) return Result::NewerSchema;
  return replaceLine(withPinned(e->line, pinned, std::max(now, e->header.updated)));
}

TaskList::Result TaskList::setDue(const std::string& id, bool hasDue, int64_t due, int64_t now) {
  if (!list.loaded()) return Result::IoError;
  const auto* e = list.entry(id);
  if (!e || e->header.isDeleted()) return Result::NotFound;
  if (e->header.version > kSchemaVersion) return Result::NewerSchema;
  return replaceLine(withDue(e->line, hasDue, due, std::max(now, e->header.updated)));
}

TaskList::Result TaskList::tick(const std::string& id, const DayContext& ctx, std::optional<int64_t>* newDue) {
  if (newDue) newDue->reset();
  if (!list.loaded()) return Result::IoError;
  const Task* t = find(id);
  if (!t) return Result::NotFound;
  if (!t->rep.active()) return setDone(id, true, ctx.now);
  TaskEdit edit;
  edit.done = true;
  const Result r = update(id, edit, ctx.now, ctx);
  if (r == Result::Ok && newDue) *newDue = find(id)->due;
  return r;
}

TaskList::Result TaskList::untick(const std::string& id, const DayContext& ctx) {
  if (!list.loaded()) return Result::IoError;
  const Task* t = find(id);
  const auto* e = list.entry(id);
  if (!t || !e) return Result::NotFound;
  if (e->header.version > kSchemaVersion) return Result::NewerSchema;
  if (!tickedToday(*t, ctx)) return Result::NotFound;  // another Day, or the due date or rule changed since
  return replaceLine(withUntick(e->line, *t, std::max(ctx.now, e->header.updated)));
}

TaskList::Result TaskList::update(const std::string& id, const TaskEdit& edit, int64_t stamp, const DayContext& ctx) {
  if (!list.loaded()) return Result::IoError;
  const Task* t = find(id);
  const auto* e = list.entry(id);
  if (!t || !e) return Result::NotFound;
  if (e->header.version > kSchemaVersion) return Result::NewerSchema;
  if (edit.title && edit.title->empty()) return Result::BadTitle;
  const RepeatRule rule = edit.rep ? *edit.rep : t->rep;
  // A recurring Task is never done: a rule on a done Task reopens it, which counts like un-ticking.
  const bool reopens = rule.active() && t->done;
  if (((edit.done && !*edit.done) || reopens) && t->done && !canOpenAnother(openCount())) return Result::CapReached;
  // A "done" that does not change keeps the completion time.
  TaskEdit applied = edit;
  if (applied.done && *applied.done == t->done) applied.done.reset();

  // A recurring Task always has a due date and never ends up done.
  if (reopens) applied.done = false;
  if (rule.active()) {
    const bool dueAfterEdit = applied.setDue ? applied.hasDue : t->hasDue;
    const int64_t currentDue = applied.setDue ? applied.due : t->due;
    const bool ticking = applied.done && *applied.done;
    if (ticking || !dueAfterEdit) {
      if (!ctx.valid) return Result::NoClock;
      applied.setDue = true;
      applied.hasDue = true;
      applied.due =
          ticking ? nextDue(rule, dueAfterEdit ? currentDue : ctx.today, ctx.today) : firstOnOrAfter(rule, ctx.today);
      if (!dayIsStorable(applied.due)) return Result::DueOutOfRange;  // past 9999-12-31: nothing changes
    }
    if (ticking) {
      // What the Task looks like just before this tick rolls it, for untick(). The untick keeps the rule, so it
      // gets a due date even when this request is the one adding the rule to a Task without one.
      applied.undoHasDue = true;
      applied.undoDue = dueAfterEdit ? currentDue : firstOnOrAfter(rule, ctx.today);
      applied.undoPinned = applied.pinned ? *applied.pinned : t->pinned;
      applied.done.reset();
      applied.pinned = false;
      applied.stampTickTime = true;
    }
  }
  return replaceLine(withEdit(e->line, applied, stamp, e->header.updated));
}

TaskList::Result TaskList::remove(const std::string& id, int64_t now) {
  if (!list.loaded()) return Result::IoError;
  return fromStore(list.remove(id, now));
}

}  // namespace tasks
