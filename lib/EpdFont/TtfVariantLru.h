#pragma once
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

// Least-recently-used bookkeeping for TTF size variants. Variants borrow the
// master font's FreeType faces, so evicting one only frees its glyph caches;
// the caller destroys the evicted variant (never the master).
namespace ttfshare {

class VariantLru {
 public:
  explicit VariantLru(const size_t capacity) : capacity_(capacity) {}

  bool contains(const int id) const { return find(id) != entries_.end(); }

  // Marks `id` most recently used. False if it is not tracked.
  bool touch(const int id) {
    const auto it = find(id);
    if (it == entries_.end()) return false;
    it->lastUse = ++clock_;
    return true;
  }

  // Drops the least recently used id when the set is full, reporting it through `evicted`. Call before building a
  // new variant so at most capacity variants ever coexist; add() then finds room.
  bool evictOldestIfFull(int& evicted) {
    if (entries_.size() < capacity_ || entries_.empty()) return false;
    const auto oldest = std::min_element(entries_.begin(), entries_.end(),
                                         [](const Entry& a, const Entry& b) { return a.lastUse < b.lastUse; });
    evicted = oldest->id;
    entries_.erase(oldest);
    return true;
  }

  // Tracks a new id. When already full, the least recently used id is dropped
  // first and reported through `evicted` (returns true).
  bool add(const int id, int& evicted) {
    bool didEvict = false;
    if (entries_.size() >= capacity_ && !entries_.empty()) {
      const auto oldest = std::min_element(entries_.begin(), entries_.end(),
                                           [](const Entry& a, const Entry& b) { return a.lastUse < b.lastUse; });
      evicted = oldest->id;
      entries_.erase(oldest);
      didEvict = true;
    }
    entries_.push_back({id, ++clock_});
    return didEvict;
  }

  void clear() { entries_.clear(); }
  size_t size() const { return entries_.size(); }

 private:
  struct Entry {
    int id;
    uint32_t lastUse;
  };
  std::vector<Entry>::iterator find(const int id) {
    return std::find_if(entries_.begin(), entries_.end(), [id](const Entry& e) { return e.id == id; });
  }
  std::vector<Entry>::const_iterator find(const int id) const {
    return std::find_if(entries_.begin(), entries_.end(), [id](const Entry& e) { return e.id == id; });
  }
  size_t capacity_;
  uint32_t clock_ = 0;
  std::vector<Entry> entries_;
};

}  // namespace ttfshare
