#include "EditableStore.h"

#include <algorithm>
#include <numeric>

namespace records {

EditableStore::EditableStore(RecordIo& ioRef, std::string p, uint32_t maxVer, size_t cap)
    : io(ioRef), path(std::move(p)), maxVersion(maxVer), maxLive(cap) {}

bool EditableStore::load() {
  items.clear();
  skipped = 0;
  oom = false;
  tempPending = false;
  stateUnknown = false;
  stale = false;
  PsramString data;
  auto r = io.readAll(path.c_str(), kMaxFileBytes, data);
  if (r == RecordIo::ReadResult::Missing) r = recoverTemp(data);
  if (r == RecordIo::ReadResult::Missing) return true;
  if (r == RecordIo::ReadResult::OutOfMemory) {
    oom = true;
    return false;
  }
  if (r == RecordIo::ReadResult::Error) return false;
  size_t pos = 0;
  while (pos < data.size()) {
    size_t end = data.find('\n', pos);
    if (end == std::string::npos) end = data.size();
    const std::string_view line = std::string_view(data).substr(pos, end - pos);
    pos = end + 1;
    if (line.empty()) continue;
    Entry e;
    if (line.size() > kMaxLineBytes || !parseHeader(line, e.header)) {
      skipped++;
      continue;
    }
    const size_t at = static_cast<size_t>(
        std::find_if(items.begin(), items.end(), [&](const Entry& x) { return x.header.id == e.header.id; }) -
        items.begin());
    if (at == items.size() && !reserveOneMore(items)) return failOutOfMemory();
    if (!assignChecked(e.line, line)) return failOutOfMemory();
    if (at < items.size())
      items[at] = std::move(e);
    else
      items.push_back(std::move(e));
  }
  return true;
}

// persist() replaces the file with a rename that may remove the old file first
// (SDK replaceFile). A power cut or failed rename between the two steps leaves
// only the temp file, which was fully written and closed before the rename was
// tried. Adopt it when it ends on a complete line.
RecordIo::ReadResult EditableStore::recoverTemp(PsramString& data) {
  const std::string tmp = path + ".tmp";
  const auto r = io.readAll(tmp.c_str(), kMaxFileBytes, data);
  if (r != RecordIo::ReadResult::Ok) return r;
  if (!data.empty() && data.back() != '\n') {
    data.clear();
    return RecordIo::ReadResult::Missing;  // cut write: never adopt a partial file
  }
  // The data is used either way; until the rename works, saves are refused (see persist()).
  if (!io.rename(tmp.c_str(), path.c_str())) tempPending = true;
  return r;
}

bool EditableStore::failOutOfMemory() {
  items.clear();
  oom = true;
  return false;
}

const EditableStore::Entry* EditableStore::find(const std::string& id) const {
  const auto it = std::find_if(items.begin(), items.end(), [&](const Entry& e) { return e.header.id == id; });
  return it == items.end() ? nullptr : &*it;
}

size_t EditableStore::liveCount() const {
  return static_cast<size_t>(
      std::count_if(items.begin(), items.end(), [](const Entry& e) { return !e.header.isDeleted(); }));
}

EditableStore::Result EditableStore::put(const std::string& line) {
  return putRange(&line, 1);
}

EditableStore::Result EditableStore::putAll(const std::vector<std::string>& lines) {
  return putRange(lines.data(), lines.size());
}

EditableStore::Result EditableStore::putRange(const std::string* lines, size_t count) {
  if (count == 0) return Result::Ok;
  // Undo slots are reserved up front with a probe: no allocation can fail while applying, and no line is copied.
  std::vector<Undo, PsramAllocator<Undo>> undo;
  if (!psram::canAllocate(count * sizeof(Undo))) return Result::OutOfMemory;
  undo.reserve(count);
  auto rollback = [&]() {
    for (auto it = undo.rbegin(); it != undo.rend(); ++it) {
      if (it->appended)
        items.pop_back();
      else
        items[it->index] = std::move(it->previous);
    }
  };
  for (size_t i = 0; i < count; ++i) {
    const Result r = applyOne(lines[i], undo.emplace_back());
    if (r != Result::Ok) {
      undo.pop_back();
      rollback();
      return r;
    }
  }
  const Result r = persist();
  if (r != Result::Ok) rollback();
  return r;
}

EditableStore::Result EditableStore::applyOne(const std::string& line, Undo& undo) {
  if (line.size() > kMaxLineBytes || line.find('\n') != std::string::npos) return Result::TooLarge;
  Entry fresh;
  if (!parseHeader(line, fresh.header) || fresh.header.version > maxVersion) return Result::BadRecord;
  if (!assignChecked(fresh.line, line)) return Result::OutOfMemory;

  const size_t index = static_cast<size_t>(
      std::find_if(items.begin(), items.end(), [&](const Entry& x) { return x.header.id == fresh.header.id; }) -
      items.begin());
  const bool exists = index < items.size();
  if (exists && items[index].header.version > maxVersion) return Result::NewerSchema;
  if (maxLive > 0 && !fresh.header.isDeleted() && (!exists || items[index].header.isDeleted()) &&
      liveCount() >= maxLive) {
    return Result::CapReached;
  }

  if (!exists && !reserveOneMore(items)) return Result::OutOfMemory;

  undo.index = index;
  undo.appended = !exists;
  if (exists) {
    undo.previous = std::move(items[index]);
    items[index] = std::move(fresh);
  } else {
    items.push_back(std::move(fresh));
  }
  return Result::Ok;
}

EditableStore::Result EditableStore::markDeleted(const std::string& id, int64_t now) {
  const Entry* e = find(id);
  if (!e) return Result::NotFound;
  if (e->header.version > maxVersion) return Result::NewerSchema;
  const std::string line = withDeleted(e->line, now);
  if (line.empty()) return Result::BadRecord;
  return put(line);
}

EditableStore::Result EditableStore::persist() {
  const size_t total = std::accumulate(items.begin(), items.end(), size_t{0},
                                       [](size_t sum, const Entry& e) { return sum + e.line.size() + 1; });
  if (stale) return Result::IoError;  // another store saved this file: reload first
  if (total > kMaxFileBytes) return Result::TooLarge;
  const std::string tmp = path + ".tmp";
  if (stateUnknown) {
    size_t existing = 0;
    const auto there = io.fileSize(path.c_str(), existing);
    if (there == RecordIo::ReadResult::Ok) {
      io.remove(tmp.c_str());  // the old file survived; the temp file holds the save that was reported failed
    } else if (there == RecordIo::ReadResult::Missing) {
      tempPending = true;  // the temp file is the only complete copy: promote it below
    } else {
      return Result::IoError;  // still unknown: touch neither file
    }
    stateUnknown = false;
  }
  if (tempPending) {
    if (!io.rename(tmp.c_str(), path.c_str())) {
      // The same file can be loaded by more than one store (the Habits screen and the Habit linker): another
      // one may already have promoted the temp file, and may have edited it since. This store's Records are then
      // stale, so refuse the save: the caller reloads (the next screen entry does) and the edit can be retried.
      size_t ignored = 0;
      if (io.fileSize(tmp.c_str(), ignored) == RecordIo::ReadResult::Missing &&
          io.fileSize(path.c_str(), ignored) == RecordIo::ReadResult::Ok) {
        tempPending = false;
        stale = true;
      }
      return Result::IoError;  // otherwise the temp file stays the safe copy
    }
    tempPending = false;
  }
  PsramString data;
  if (total > 0) {
    // reserve() from an empty string allocates max(total, 30) + 1 bytes.
    if (!psram::canAllocate((total > 30 ? total : 30) + 1)) return Result::OutOfMemory;
    data.reserve(total);
  }
  for (const Entry& e : items) {
    data.append(e.line.data(), e.line.size());
    data += '\n';
  }
  const size_t slash = path.rfind('/');
  if (slash != std::string::npos && slash > 0 && !io.ensureDir(path.substr(0, slash).c_str())) return Result::IoError;
  if (!io.writeFile(tmp.c_str(), data)) {
    io.remove(tmp.c_str());
    return Result::IoError;
  }
  if (io.rename(tmp.c_str(), path.c_str())) return Result::Ok;
  size_t size = 0;
  switch (io.fileSize(path.c_str(), size)) {
    case RecordIo::ReadResult::Ok:
      io.remove(tmp.c_str());  // the old file is intact and stays the saved state
      return Result::IoError;
    case RecordIo::ReadResult::Missing:
      // The old file is gone and the complete temp file holds this save: load() adopts it, so report the save
      // (a retry would add a duplicate) and promote it before the next one.
      tempPending = true;
      return Result::Ok;
    default:
      // Whether the old file survived is unknown, but the temp file is complete: one more rename settles it
      // either way (replacing the old file or taking its place), and then this save did happen.
      if (io.rename(tmp.c_str(), path.c_str())) return Result::Ok;
      stateUnknown = true;  // keep both files and refuse saves until the main file can be checked
      return Result::IoError;
  }
}

}  // namespace records
