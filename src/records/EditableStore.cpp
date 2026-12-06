#include "EditableStore.h"

namespace records {

EditableStore::EditableStore(RecordIo& ioRef, std::string p, uint32_t maxVer, size_t cap)
    : io(ioRef), path(std::move(p)), maxVersion(maxVer), maxLive(cap) {}

bool EditableStore::load() {
  items.clear();
  skipped = 0;
  std::string data;
  const auto r = io.readAll(path.c_str(), kMaxFileBytes, data);
  if (r == RecordIo::ReadResult::Missing) return true;
  if (r == RecordIo::ReadResult::Error) return false;
  size_t pos = 0;
  while (pos < data.size()) {
    size_t end = data.find('\n', pos);
    if (end == std::string::npos) end = data.size();
    const std::string_view line(data.data() + pos, end - pos);
    pos = end + 1;
    if (line.empty()) continue;
    Entry e;
    if (line.size() > kMaxLineBytes || !parseHeader(line, e.header)) {
      skipped++;
      continue;
    }
    e.line = std::string(line);
    bool replaced = false;
    for (Entry& old : items) {
      if (old.header.id == e.header.id) {
        old = std::move(e);
        replaced = true;
        break;
      }
    }
    if (!replaced) items.push_back(std::move(e));
  }
  return true;
}

const EditableStore::Entry* EditableStore::find(const std::string& id) const {
  for (const Entry& e : items) {
    if (e.header.id == id) return &e;
  }
  return nullptr;
}

size_t EditableStore::liveCount() const {
  size_t n = 0;
  for (const Entry& e : items) {
    if (!e.header.isDeleted()) n++;
  }
  return n;
}

EditableStore::Result EditableStore::put(const std::string& line) {
  if (line.size() > kMaxLineBytes || line.find('\n') != std::string::npos) return Result::TooLarge;
  Entry fresh;
  if (!parseHeader(line, fresh.header) || fresh.header.version > maxVersion) return Result::BadRecord;
  fresh.line = line;

  size_t index = items.size();
  for (size_t i = 0; i < items.size(); i++) {
    if (items[i].header.id == fresh.header.id) {
      index = i;
      break;
    }
  }
  const bool exists = index < items.size();
  if (exists && items[index].header.version > maxVersion) return Result::NewerSchema;
  if (maxLive > 0 && !fresh.header.isDeleted() && (!exists || items[index].header.isDeleted()) &&
      liveCount() >= maxLive) {
    return Result::CapReached;
  }

  Entry previous;
  if (exists) {
    previous = std::move(items[index]);
    items[index] = std::move(fresh);
  } else {
    items.push_back(std::move(fresh));
  }
  const Result r = persist();
  if (r != Result::Ok) {
    if (exists)
      items[index] = std::move(previous);
    else
      items.pop_back();
  }
  return r;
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
  std::string data;
  for (const Entry& e : items) {
    data += e.line;
    data += '\n';
  }
  if (data.size() > kMaxFileBytes) return Result::TooLarge;
  const size_t slash = path.rfind('/');
  if (slash != std::string::npos && slash > 0 && !io.ensureDir(path.substr(0, slash).c_str())) return Result::IoError;
  const std::string tmp = path + ".tmp";
  if (!io.writeFile(tmp.c_str(), data) || !io.rename(tmp.c_str(), path.c_str())) {
    io.remove(tmp.c_str());
    return Result::IoError;
  }
  return Result::Ok;
}

}  // namespace records
