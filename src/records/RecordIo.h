#pragma once

#include <cstddef>
#include <string>
#include <string_view>

#include "PsramAllocator.h"

// The only file access the Record stores use. Firmware: SdRecordIo (SD card).
// Host tests: an in-memory fake. Paths are absolute.
namespace records {

class RecordIo {
 public:
  enum class ReadResult { Ok, Missing, Error, OutOfMemory };

  virtual ~RecordIo() = default;

  // Whole file into `out` (PSRAM). Error when larger than `cap` (nothing is allocated for it);
  // OutOfMemory when PSRAM cannot hold it.
  virtual ReadResult readAll(const char* path, size_t cap, PsramString& out) = 0;
  // The last min(size, maxBytes) bytes.
  virtual ReadResult readTail(const char* path, size_t maxBytes, PsramString& out) = 0;
  // Create or overwrite (not atomic: callers write a temp file, then rename).
  virtual bool writeFile(const char* path, std::string_view data) = 0;
  // Move over `to`, replacing it.
  // Replaces `to` with `from`. Fails without touching `to` when `from` is missing.
  virtual bool rename(const char* from, const char* to) = 0;
  virtual bool remove(const char* path) = 0;
  // Add to the end, creating the file. May leave a partial write when it fails.
  virtual bool appendFile(const char* path, std::string_view data) = 0;
  // Missing only when the file is confirmed absent; Error when it exists but could not be opened.
  virtual ReadResult fileSize(const char* path, size_t& size) = 0;
  virtual bool truncate(const char* path, size_t size) = 0;
  virtual bool ensureDir(const char* path) = 0;
};

}  // namespace records
