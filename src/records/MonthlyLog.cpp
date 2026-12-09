#include "MonthlyLog.h"

#include <algorithm>
#include <cstdio>

namespace records {

MonthlyLog::MonthlyLog(RecordIo& ioRef, std::string d, uint32_t maxVer)
    : io(ioRef), dir(std::move(d)), maxVersion(maxVer) {}

std::string MonthlyLog::pathFor(int year, int month) const {
  char name[24];
  snprintf(name, sizeof(name), "/%04d-%02d.jsonl", year, month);
  return dir + name;
}

MonthlyLog::Result MonthlyLog::append(int year, int month, const std::string& line) {
  if (line.size() > kMaxLineBytes || line.find('\n') != std::string::npos) return Result::TooLarge;
  Header h;
  if (!parseHeader(line, h)) return Result::BadRecord;
  if (h.version > maxVersion) return Result::NewerSchema;
  const std::string path = pathFor(year, month);
  // The cache only holds while nobody else appended: another writer of the same month (Tasks and the habit
  // calendar each own a log) would otherwise have its line cut off by our rollback.
  const bool cached = !checkedPath.empty() && checkedPath == path;
  const size_t cachedSize = checkedSize;
  checkedPath.clear();
  size_t size = 0;
  const auto sized = io.fileSize(path.c_str(), size);
  // A month that exists but cannot be measured must not be treated as new: a failed append would remove it.
  if (sized == RecordIo::ReadResult::Error || sized == RecordIo::ReadResult::OutOfMemory) return Result::IoError;
  const bool existed = sized == RecordIo::ReadResult::Ok;
  const bool known = cached && existed && size == cachedSize;
  if (!known && !io.ensureDir(dir.c_str())) return Result::IoError;

  if (!known && existed && size > 0) {
    // Trim a torn last line so the new line starts on its own.
    size_t keep = size;
    const Result complete = completeSize(path, size, keep);
    if (complete != Result::Ok) return complete;
    if (keep != size) {
      if (!io.truncate(path.c_str(), keep)) return Result::IoError;
      size = keep;
    }
  }
  // A file past the cap could not be read back, so refuse the line rather than lose the whole month.
  if (size + line.size() + 1 > kMaxFileBytes) return Result::TooLarge;
  if (!io.appendFile(path.c_str(), line + "\n")) {
    if (existed)
      io.truncate(path.c_str(), size);
    else
      io.remove(path.c_str());
    return Result::IoError;
  }
  checkedPath = path;
  checkedSize = size + line.size() + 1;
  return Result::Ok;
}

bool MonthlyLog::readMonth(int year, int month, LineList& lines) const {
  lines.clear();
  readOom = false;
  PsramString data;
  const std::string path = pathFor(year, month);
  const auto r = io.readAll(path.c_str(), kMaxFileBytes, data);
  if (r == RecordIo::ReadResult::Missing) return true;
  if (r == RecordIo::ReadResult::OutOfMemory) {
    readOom = true;
    return false;
  }
  if (r == RecordIo::ReadResult::Error) return false;
  size_t pos = 0;
  while (true) {
    const size_t end = data.find('\n', pos);
    if (end == std::string::npos) break;  // no newline: torn last line, ignored
    const std::string_view line = std::string_view(data).substr(pos, end - pos);
    pos = end + 1;
    Header h;
    if (line.size() > kMaxLineBytes || !parseHeader(line, h)) continue;
    PsramString copy;
    if (!reserveOneMore(lines) || !assignChecked(copy, line)) {
      lines.clear();
      readOom = true;
      return false;
    }
    lines.push_back(std::move(copy));
  }
  return true;
}

MonthlyLog::Result MonthlyLog::completeSize(const std::string& path, size_t size, size_t& complete) const {
  complete = size;
  if (size == 0) return Result::Ok;
  PsramString tail;
  const auto tr = io.readTail(path.c_str(), kMaxLineBytes + 8, tail);
  if (tr == RecordIo::ReadResult::OutOfMemory) return Result::OutOfMemory;
  if (tr != RecordIo::ReadResult::Ok) return Result::IoError;
  if (tail.empty() || tail.back() == '\n') return Result::Ok;
  const size_t nl = tail.rfind('\n');
  if (nl == std::string::npos && size > tail.size()) return Result::IoError;
  complete = size - (nl == std::string::npos ? tail.size() : tail.size() - (nl + 1));
  return Result::Ok;
}

MonthlyLog::Result MonthlyLog::hasRoomFor(int year, int month, size_t lineBytes) const {
  if (lineBytes > kMaxLineBytes) return Result::TooLarge;
  size_t size = 0;
  const std::string path = pathFor(year, month);
  const auto sized = io.fileSize(path.c_str(), size);
  if (sized == RecordIo::ReadResult::Missing) return Result::Ok;
  if (sized != RecordIo::ReadResult::Ok) return Result::IoError;
  // Measured like append(): a torn last line is trimmed before the new line is written.
  size_t complete = size;
  const Result r = completeSize(path, size, complete);
  if (r != Result::Ok) return r;
  return complete + lineBytes + 1 > kMaxFileBytes ? Result::TooLarge : Result::Ok;
}

LineList MonthlyLog::latestPerId(const LineList& lines, bool includeDeleted, bool* outOfMemory) {
  // Indexes into `lines`, so no line is copied; an id is the first appearance.
  std::vector<std::pair<std::string, size_t>> latest;  // id, index of newest line
  for (size_t i = 0; i < lines.size(); i++) {
    const PsramString& line = lines[i];
    Header h;
    if (!parseHeader(line, h)) continue;
    const auto it = std::find_if(latest.begin(), latest.end(), [&](const auto& entry) { return entry.first == h.id; });
    if (it != latest.end())
      it->second = i;
    else
      latest.emplace_back(h.id, i);
  }
  // On out of memory the result is cut short (empty or partial) rather than crashing.
  LineList out;
  for (auto& entry : latest) {
    Header h;
    if (!includeDeleted && !(parseHeader(lines[entry.second], h) && !h.isDeleted())) continue;
    PsramString copy;
    if (!reserveOneMore(out) || !assignChecked(copy, lines[entry.second])) {
      if (outOfMemory) *outOfMemory = true;
      break;
    }
    out.push_back(std::move(copy));
  }
  return out;
}

}  // namespace records
