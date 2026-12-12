#pragma once

#include <algorithm>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "EditableStore.h"
#include "PsramAllocator.h"

namespace records {

// Maps a storage result to a list's own Result enum. The enum needs Ok, NotFound, NewerSchema, TooLarge,
// OutOfMemory and IoError; `cap` is its name for "too many Records". A bad Record and an I/O error both map to
// IoError.
template <typename R>
R listResult(EditableStore::Result r, R cap) {
  using S = EditableStore::Result;
  switch (r) {
    case S::Ok:
      return R::Ok;
    case S::NotFound:
      return R::NotFound;
    case S::CapReached:
      return cap;
    case S::NewerSchema:
      return R::NewerSchema;
    case S::TooLarge:
      return R::TooLarge;
    case S::OutOfMemory:
      return R::OutOfMemory;
    case S::BadRecord:
    case S::IoError:
      break;
  }
  return R::IoError;
}

// The parsed, editable list of one Record file (Tasks, Habits): the EditableStore plus the live Records parsed
// from it, rebuilt after every change. T needs a std::string `id`. The type's own rules (limits, edits) stay in
// its list class; this holds what both share: load, rebuild, find, replace and delete.
//
// Out of memory: the cache is sized with a probe first (a failed allocation inside the vector would abort).
// When the cache cannot be rebuilt the list is closed and the file is left as saved; reopening reloads it.
template <typename T>
class RecordList {
 public:
  using Vec = std::vector<T, PsramAllocator<T>>;
  // Parses one live Record line. Sets *outOfMemory when it failed for lack of memory.
  using ParseFn = bool (*)(std::string_view line, T& out, bool* outOfMemory);
  // Called after every rebuild (ok = false when it ran out of memory) and after a failed load, with the cache
  // as it is then (empty on failure).
  using ChangedFn = void (*)(bool ok, const Vec& items);

  RecordList(RecordIo& io, std::string path, uint32_t maxVersion, size_t maxLive, ParseFn parse,
             ChangedFn changed = nullptr)
      : store_(io, std::move(path), maxVersion, maxLive), maxVersion_(maxVersion), parse_(parse), changed_(changed) {}

  // False when the file can't be read or the cache can't be built (the list is then empty and closed).
  bool load() {
    loaded_ = store_.load();
    if (loaded_ && !rebuild()) loaded_ = false;
    if (!loaded_) {
      cache_.clear();
      if (changed_) changed_(false, cache_);
    }
    return loaded_;
  }
  bool loaded() const { return loaded_; }

  // Live Records in file order. Valid until the next change.
  const Vec& items() const { return cache_; }
  const T* find(std::string_view id) const {
    const auto it =
        std::find_if(cache_.begin(), cache_.end(), [id](const T& t) { return std::string_view(t.id) == id; });
    return it == cache_.end() ? nullptr : &*it;
  }
  // The stored line and header of a Record (also a deleted one), or null.
  const EditableStore::Entry* entry(const std::string& id) const { return store_.find(id); }
  const EditableStore& store() const { return store_; }

  // Adds or replaces a Record and rebuilds the cache. OutOfMemory also when only the rebuild ran out: the file is
  // saved, the list is closed.
  EditableStore::Result put(const std::string& line) {
    const auto r = store_.put(line);
    if (r == EditableStore::Result::Ok && !rebuild()) return closeAfterOom();
    return r;
  }
  // Like put(), but an empty line is an I/O error.
  EditableStore::Result replace(const std::string& line) {
    if (line.empty()) return EditableStore::Result::IoError;
    return put(line);
  }
  // Marks a Record deleted (a Record with a newer schema is never touched) and rebuilds the cache.
  EditableStore::Result remove(const std::string& id, int64_t now) {
    if (const auto* e = store_.find(id); e && e->header.version > maxVersion_)
      return EditableStore::Result::NewerSchema;
    const auto r = store_.markDeleted(id, now > 0 ? now : 1);  // a deleted mark of 0 would read as live
    if (r == EditableStore::Result::Ok && !rebuild()) return closeAfterOom();
    return r;
  }

 private:
  EditableStore::Result closeAfterOom() {
    loaded_ = false;  // the file is right; the in-memory view is not. Reopening reloads it.
    return EditableStore::Result::OutOfMemory;
  }

  bool rebuild() {
    const bool ok = fill();
    if (changed_) changed_(ok, cache_);
    return ok;
  }

  bool fill() {
    cache_.clear();
    const auto& all = store_.entries();
    const size_t live =
        static_cast<size_t>(std::count_if(all.begin(), all.end(), [](const auto& e) { return !e.header.isDeleted(); }));
    // Exact reserve, probed first: a failed allocation inside the vector would abort (no exceptions).
    if (live > cache_.capacity()) {
      if (!psram::canAllocate(live * sizeof(T))) return false;
      cache_.reserve(live);
    }
    for (const auto& e : all) {
      if (e.header.isDeleted()) continue;
      T t;
      bool oom = false;
      if (parse_(e.line, t, &oom)) {
        cache_.push_back(std::move(t));
      } else if (oom) {
        cache_.clear();
        return false;
      }
    }
    return true;
  }

  EditableStore store_;
  uint32_t maxVersion_;
  ParseFn parse_;
  ChangedFn changed_;
  Vec cache_;
  bool loaded_ = false;
};

}  // namespace records
