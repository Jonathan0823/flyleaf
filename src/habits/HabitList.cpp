#include "HabitList.h"

#include <algorithm>
#include <cstring>

#include "records/RecordId.h"

namespace habits {

using StoreResult = records::EditableStore::Result;

HabitList::HabitList(records::RecordIo& io, const char* path)
    : store(io, path, kSchemaVersion, kMaxHabits), isDefaultFile(std::strcmp(path, kHabitsPath) == 0) {}

HabitList::Result HabitList::fromStore(StoreResult r) {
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

bool HabitList::rebuildCache() {
  const bool ok = fillCache();
  if (isDefaultFile) {
    const bool any = std::any_of(cache.begin(), cache.end(), [](const Habit& h) { return h.link != Link::None; });
    linkedState = !ok ? LinkedState::Unknown : any ? LinkedState::Some : LinkedState::None;
  }
  return ok;
}

bool HabitList::fillCache() {
  cache.clear();
  const auto& entries = store.entries();
  const size_t live = static_cast<size_t>(
      std::count_if(entries.begin(), entries.end(), [](const auto& e) { return !e.header.isDeleted(); }));
  if (live > cache.capacity()) {
    if (!records::psram::canAllocate(live * sizeof(Habit))) return false;
    cache.reserve(live);
  }
  for (const auto& e : store.entries()) {
    if (e.header.isDeleted()) continue;
    Habit h;
    bool oom = false;
    if (parseHabit(e.line, h, &oom)) {
      cache.push_back(std::move(h));
    } else if (oom) {
      cache.clear();
      return false;
    }
  }
  return true;
}

bool HabitList::load() {
  isLoaded = store.load();
  if (isLoaded && !rebuildCache()) isLoaded = false;
  if (!isLoaded) {
    cache.clear();
    if (isDefaultFile) linkedState = LinkedState::Unknown;
  }
  return isLoaded;
}

const Habit* HabitList::find(std::string_view id) const {
  const auto it =
      std::find_if(cache.begin(), cache.end(), [id](const Habit& h) { return std::string_view(h.id) == id; });
  return it == cache.end() ? nullptr : &*it;
}

HabitList::Result HabitList::closeAfterOom() {
  isLoaded = false;
  return Result::OutOfMemory;
}

HabitList::Result HabitList::replaceLine(const std::string& line) {
  if (line.empty()) return Result::IoError;
  const Result r = fromStore(store.put(line));
  if (r == Result::Ok && !rebuildCache()) return closeAfterOom();
  return r;
}

HabitList::Result HabitList::add(std::string_view title, Link link, uint32_t amount, int64_t now, uint32_t random,
                                 std::string* newId) {
  if (!isLoaded) return Result::IoError;
  const std::string clean = tasks::cleanTitle(title);
  if (clean.empty()) return Result::BadTitle;
  if (!validLink(link, amount)) return Result::BadLink;
  if (store.liveCount() >= kMaxHabits) return Result::CapReached;
  const std::string id = records::makeId(now > 0 ? now * 1000 : 0, random);
  const Result r = fromStore(store.put(newHabitLine(id, now, clean, link, link == Link::None ? 0 : amount)));
  if (r != Result::Ok) return r;
  if (!rebuildCache()) return closeAfterOom();
  if (newId) *newId = id;
  return Result::Ok;
}

HabitList::Result HabitList::update(const std::string& id, const HabitEdit& edit, int64_t stamp) {
  if (!isLoaded) return Result::IoError;
  const auto* e = store.find(id);
  if (!e || e->header.isDeleted()) return Result::NotFound;
  if (e->header.version > kSchemaVersion) return Result::NewerSchema;
  if (edit.title && edit.title->empty()) return Result::BadTitle;
  if (edit.setLink && !validLink(edit.link, edit.amount)) return Result::BadLink;
  return replaceLine(withEdit(e->line, edit, stamp));
}

HabitList::Result HabitList::setBest(const std::string& id, uint32_t best, int64_t now) {
  if (!isLoaded) return Result::IoError;
  const Habit* h = find(id);
  const auto* e = store.find(id);
  if (!h || !e) return Result::NotFound;
  if (e->header.version > kSchemaVersion) return Result::NewerSchema;
  if (h->best == best) return Result::Ok;
  const int64_t stamp = now > h->updated ? now : h->updated;
  return replaceLine(withBest(e->line, best, stamp));
}

HabitList::Result HabitList::remove(const std::string& id, int64_t now) {
  if (!isLoaded) return Result::IoError;
  if (const auto* e = store.find(id); e && e->header.version > kSchemaVersion) return Result::NewerSchema;
  const Result r = fromStore(store.markDeleted(id, now > 0 ? now : 1));
  if (r == Result::Ok && !rebuildCache()) return closeAfterOom();
  return r;
}

}  // namespace habits
