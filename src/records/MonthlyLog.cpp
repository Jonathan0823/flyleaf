#include "MonthlyLog.h"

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
  if (!io.ensureDir(dir.c_str())) return Result::IoError;

  const std::string path = pathFor(year, month);
  size_t size = 0;
  const bool existed = io.fileSize(path.c_str(), size);
  if (existed && size > 0) {
    // Trim a torn last line so the new line starts on its own.
    std::string tail;
    if (io.readTail(path.c_str(), kMaxLineBytes + 8, tail) != RecordIo::ReadResult::Ok) return Result::IoError;
    if (!tail.empty() && tail.back() != '\n') {
      const size_t nl = tail.rfind('\n');
      if (nl == std::string::npos && size > tail.size()) return Result::IoError;
      const size_t keep = size - (nl == std::string::npos ? tail.size() : tail.size() - (nl + 1));
      if (!io.truncate(path.c_str(), keep)) return Result::IoError;
      size = keep;
    }
  }
  if (!io.appendFile(path.c_str(), line + "\n")) {
    if (existed)
      io.truncate(path.c_str(), size);
    else
      io.remove(path.c_str());
    return Result::IoError;
  }
  return Result::Ok;
}

bool MonthlyLog::readMonth(int year, int month, std::vector<std::string>& lines) const {
  lines.clear();
  std::string data;
  const std::string path = pathFor(year, month);
  const auto r = io.readAll(path.c_str(), kMaxFileBytes, data);
  if (r == RecordIo::ReadResult::Missing) return true;
  if (r == RecordIo::ReadResult::Error) return false;
  size_t pos = 0;
  while (true) {
    const size_t end = data.find('\n', pos);
    if (end == std::string::npos) break;  // no newline: torn last line, ignored
    const std::string_view line(data.data() + pos, end - pos);
    pos = end + 1;
    Header h;
    if (line.size() <= kMaxLineBytes && parseHeader(line, h)) lines.emplace_back(line);
  }
  return true;
}

std::vector<std::string> MonthlyLog::latestPerId(const std::vector<std::string>& lines, bool includeDeleted) {
  std::vector<std::pair<std::string, std::string>> latest;  // id, line
  for (const std::string& line : lines) {
    Header h;
    if (!parseHeader(line, h)) continue;
    bool found = false;
    for (auto& entry : latest) {
      if (entry.first == h.id) {
        entry.second = line;
        found = true;
        break;
      }
    }
    if (!found) latest.emplace_back(h.id, line);
  }
  std::vector<std::string> out;
  for (auto& entry : latest) {
    Header h;
    if (includeDeleted || (parseHeader(entry.second, h) && !h.isDeleted())) out.push_back(std::move(entry.second));
  }
  return out;
}

}  // namespace records
