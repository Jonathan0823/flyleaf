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
  size_t renameCalls = 0;
  // Like the SDK replaceFile: the destination is removed before the rename fails.
  bool failRenameAfterRemove = false;
  int renameFailuresLeft = 0;  // like failRenameAfterRemove for this many renames, then renames work
  bool failTruncate = false;
  // When >= 0, this many more appendFile calls work, then the next one writes nothing and fails (once).
  int appendsBeforeFailure = -1;
  bool failReads = false;
  bool failFileSize = false;  // the size lookup cannot tell whether the file exists
  int fileSizeCalls = 0;
  int readTailCalls = 0;
  int readAllCalls = 0;
  int ensureDirCalls = 0;

  ReadResult readAll(const char* path, size_t cap, records::PsramString& out) override {
    ++readAllCalls;
    out.clear();
    if (failReads) return ReadResult::Error;
    auto it = files.find(path);
    if (it == files.end()) return ReadResult::Missing;
    if (it->second.size() > cap) return ReadResult::Error;
    if (!records::assignChecked(out, it->second)) return ReadResult::OutOfMemory;
    return ReadResult::Ok;
  }
  ReadResult readTail(const char* path, size_t maxBytes, records::PsramString& out) override {
    ++readTailCalls;
    out.clear();
    auto it = files.find(path);
    if (it == files.end()) return ReadResult::Missing;
    const std::string& d = it->second;
    const std::string part = d.size() > maxBytes ? d.substr(d.size() - maxBytes) : d;
    if (!records::assignChecked(out, part)) return ReadResult::OutOfMemory;
    return ReadResult::Ok;
  }
  bool writeFile(const char* path, std::string_view data) override {
    if (partialWriteBytes >= 0) {
      files[path] = std::string(data.substr(0, static_cast<size_t>(partialWriteBytes)));
      partialWriteBytes = -1;
      return false;
    }
    files[path] = std::string(data);
    return true;
  }
  bool rename(const char* from, const char* to) override {
    ++renameCalls;
    if (failRename) return false;
    if (files.count(from) == 0) return false;  // like SdRecordIo: no source, nothing removed
    if (failRenameAfterRemove || renameFailuresLeft > 0) {
      if (renameFailuresLeft > 0) --renameFailuresLeft;
      files.erase(to);
      return false;
    }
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
  bool appendFile(const char* path, std::string_view data) override {
    if (appendsBeforeFailure == 0) {
      appendsBeforeFailure = -1;
      return false;
    }
    if (appendsBeforeFailure > 0) --appendsBeforeFailure;
    if (partialWriteBytes >= 0) {
      files[path] += std::string(data.substr(0, static_cast<size_t>(partialWriteBytes)));
      partialWriteBytes = -1;
      return false;
    }
    files[path].append(data.data(), data.size());
    return true;
  }
  ReadResult fileSize(const char* path, size_t& size) override {
    ++fileSizeCalls;
    if (failFileSize) return ReadResult::Error;
    auto it = files.find(path);
    if (it == files.end()) return ReadResult::Missing;
    size = it->second.size();
    return ReadResult::Ok;
  }
  bool truncate(const char* path, size_t size) override {
    if (failTruncate) return false;
    auto it = files.find(path);
    if (it == files.end()) return false;
    it->second.resize(size);
    return true;
  }
  bool ensureDir(const char* path) override {
    ++ensureDirCalls;
    dirs.insert(path);
    return true;
  }
};
