#pragma once

#include <map>
#include <set>
#include <string>

#include "RecordIo.h"

// In-memory RecordIo with failure injection for power-cut tests.
class FakeRecordIo : public records::RecordIo {
 public:
  std::map<std::string, std::string> files;
  std::set<std::string> dirs;
  // When >= 0, the next writeFile/appendFile stores only this many bytes and fails.
  long partialWriteBytes = -1;
  bool failRename = false;
  bool failTruncate = false;
  bool failReads = false;

  ReadResult readAll(const char* path, size_t cap, std::string& out) override {
    out.clear();
    if (failReads) return ReadResult::Error;
    auto it = files.find(path);
    if (it == files.end()) return ReadResult::Missing;
    if (it->second.size() > cap) return ReadResult::Error;
    out = it->second;
    return ReadResult::Ok;
  }
  ReadResult readTail(const char* path, size_t maxBytes, std::string& out) override {
    out.clear();
    auto it = files.find(path);
    if (it == files.end()) return ReadResult::Missing;
    const std::string& d = it->second;
    out = d.size() > maxBytes ? d.substr(d.size() - maxBytes) : d;
    return ReadResult::Ok;
  }
  bool writeFile(const char* path, const std::string& data) override {
    if (partialWriteBytes >= 0) {
      files[path] = data.substr(0, static_cast<size_t>(partialWriteBytes));
      partialWriteBytes = -1;
      return false;
    }
    files[path] = data;
    return true;
  }
  bool rename(const char* from, const char* to) override {
    if (failRename) return false;
    auto it = files.find(from);
    if (it == files.end()) return false;
    files[to] = it->second;
    files.erase(from);
    return true;
  }
  bool remove(const char* path) override {
    files.erase(path);
    return true;
  }
  bool appendFile(const char* path, const std::string& data) override {
    if (partialWriteBytes >= 0) {
      files[path] += data.substr(0, static_cast<size_t>(partialWriteBytes));
      partialWriteBytes = -1;
      return false;
    }
    files[path] += data;
    return true;
  }
  bool fileSize(const char* path, size_t& size) override {
    auto it = files.find(path);
    if (it == files.end()) return false;
    size = it->second.size();
    return true;
  }
  bool truncate(const char* path, size_t size) override {
    if (failTruncate) return false;
    auto it = files.find(path);
    if (it == files.end()) return false;
    it->second.resize(size);
    return true;
  }
  bool ensureDir(const char* path) override {
    dirs.insert(path);
    return true;
  }
};
