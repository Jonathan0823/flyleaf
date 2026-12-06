#pragma once

#include <cstddef>
#include <string>

// The only file access the Record stores use. Firmware: SdRecordIo (SD card).
// Host tests: an in-memory fake. Paths are absolute.
namespace records {

class RecordIo {
 public:
  enum class ReadResult { Ok, Missing, Error };

  virtual ~RecordIo() = default;

  // Whole file into `out`. Error when larger than `cap` (nothing is allocated for it).
  virtual ReadResult readAll(const char* path, size_t cap, std::string& out) = 0;
  // The last min(size, maxBytes) bytes.
  virtual ReadResult readTail(const char* path, size_t maxBytes, std::string& out) = 0;
  // Create or overwrite (not atomic: callers write a temp file, then rename).
  virtual bool writeFile(const char* path, const std::string& data) = 0;
  // Move over `to`, replacing it.
  virtual bool rename(const char* from, const char* to) = 0;
  virtual bool remove(const char* path) = 0;
  // Add to the end, creating the file. May leave a partial write when it fails.
  virtual bool appendFile(const char* path, const std::string& data) = 0;
  virtual bool fileSize(const char* path, size_t& size) = 0;  // false when missing
  virtual bool truncate(const char* path, size_t size) = 0;
  virtual bool ensureDir(const char* path) = 0;
};

}  // namespace records
