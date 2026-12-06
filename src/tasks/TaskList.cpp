#include "TaskList.h"

#include <algorithm>
#include <new>

#include "records/RecordId.h"

namespace tasks {

using StoreResult = records::EditableStore::Result;

TaskList::TaskList(records::RecordIo& io, const char* path) : store(io, path, kSchemaVersion) {}

TaskList::Result TaskList::fromStore(StoreResult r) {
  switch (r) {
    case StoreResult::Ok:
      return Result::Ok;
    case StoreResult::NotFound:
      return Result::NotFound;
    case StoreResult::CapReached:
      return Result::CapReached;
    case StoreResult::NewerSchema:
      return Result::NewerSchema;
    case StoreResult::TooLarge:
      return Result::TooLarge;
    case StoreResult::OutOfMemory:
      return Result::OutOfMemory;
    case StoreResult::BadRecord:
    case StoreResult::IoError:
      break;
  }
  return Result::IoError;
}

bool TaskList::rebuildCache() {
  cache.clear();
  const auto& all = store.entries();
  const size_t live =
      static_cast<size_t>(std::count_if(all.begin(), all.end(), [](const auto& e) { return !e.header.isDeleted(); }));
  // Exact reserve, probed first: a failed allocation inside the vector would abort (no exceptions).
  if (live > cache.capacity()) {
    if (!records::psram::canAllocate(live * sizeof(Task))) return false;
    cache.reserve(live);
  }
  for (const auto& e : store.entries()) {
    if (e.header.isDeleted()) continue;
    Task t;
    bool oom = false;
    if (parseTask(e.line, t, &oom)) {
      cache.push_back(std::move(t));
    } else if (oom) {
      cache.clear();
      return false;
    }
  }
  return true;
}

bool TaskList::load() {
  isLoaded = store.load();
  if (isLoaded && !rebuildCache()) isLoaded = false;
  if (!isLoaded) cache.clear();
  return isLoaded;
}

const Task* TaskList::find(std::string_view id) const {
  const auto it = std::find_if(cache.begin(), cache.end(), [&](const Task& t) { return std::string_view(t.id) == id; });
  return it == cache.end() ? nullptr : &*it;
}

TaskList::Result TaskList::add(std::string_view title, bool hasDue, int64_t due, bool pinned, int64_t now,
                               uint32_t random, std::string* newId) {
  if (!isLoaded) return Result::IoError;
  const std::string clean = cleanTitle(title);
  if (clean.empty()) return Result::BadTitle;
  if (!canOpenAnother(openCount())) return Result::CapReached;
  const std::string id = records::makeId(now > 0 ? now * 1000 : 0, random);
  const std::string line = newTaskLine(id, now, clean, hasDue, due, pinned);
  const Result r = fromStore(store.put(line));
  if (r != Result::Ok) return r;
  if (!rebuildCache()) return closeAfterOom();
  if (newId) *newId = id;
  return Result::Ok;
}

TaskList::Result TaskList::closeAfterOom() {
  isLoaded = false;  // the file is right; the in-memory view is not. Reopening reloads it.
  return Result::OutOfMemory;
}

TaskList::Result TaskList::replaceLine(const std::string& line) {
  if (line.empty()) return Result::IoError;
  const Result r = fromStore(store.put(line));
  if (r == Result::Ok && !rebuildCache()) return closeAfterOom();
  return r;
}

TaskList::Result TaskList::setDone(const std::string& id, bool done, int64_t now) {
  if (!isLoaded) return Result::IoError;
  const Task* t = find(id);
  const auto* e = store.find(id);
  if (!t || !e) return Result::NotFound;
  if (e->header.version > kSchemaVersion) return Result::NewerSchema;
  if (t->done == done) return Result::Ok;
  if (!done && !canOpenAnother(openCount())) return Result::CapReached;
  return replaceLine(withDone(e->line, done, now, t->updated));
}

TaskList::Result TaskList::setPinned(const std::string& id, bool pinned, int64_t now) {
  if (!isLoaded) return Result::IoError;
  const auto* e = store.find(id);
  if (!e || e->header.isDeleted()) return Result::NotFound;
  if (e->header.version > kSchemaVersion) return Result::NewerSchema;
  return replaceLine(withPinned(e->line, pinned, std::max(now, e->header.updated)));
}

TaskList::Result TaskList::setDue(const std::string& id, bool hasDue, int64_t due, int64_t now) {
  if (!isLoaded) return Result::IoError;
  const auto* e = store.find(id);
  if (!e || e->header.isDeleted()) return Result::NotFound;
  if (e->header.version > kSchemaVersion) return Result::NewerSchema;
  return replaceLine(withDue(e->line, hasDue, due, std::max(now, e->header.updated)));
}

TaskList::Result TaskList::update(const std::string& id, const TaskEdit& edit, int64_t stamp) {
  if (!isLoaded) return Result::IoError;
  const Task* t = find(id);
  const auto* e = store.find(id);
  if (!t || !e) return Result::NotFound;
  if (e->header.version > kSchemaVersion) return Result::NewerSchema;
  if (edit.title && edit.title->empty()) return Result::BadTitle;
  if (edit.done && !*edit.done && t->done && !canOpenAnother(openCount())) return Result::CapReached;
  // A "done" that does not change keeps the completion time.
  TaskEdit applied = edit;
  if (applied.done && *applied.done == t->done) applied.done.reset();
  return replaceLine(withEdit(e->line, applied, stamp));
}

TaskList::Result TaskList::remove(const std::string& id, int64_t now) {
  if (!isLoaded) return Result::IoError;
  if (const auto* e = store.find(id); e && e->header.version > kSchemaVersion) return Result::NewerSchema;
  const Result r = fromStore(store.markDeleted(id, now > 0 ? now : 1));  // a deleted mark of 0 would read as live
  if (r == Result::Ok && !rebuildCache()) return closeAfterOom();
  return r;
}

}  // namespace tasks
