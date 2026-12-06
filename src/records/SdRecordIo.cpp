#include "SdRecordIo.h"

#include <HalStorage.h>
#include <Logging.h>

#include <memory>
#include <new>

namespace records {

namespace {
constexpr char TAG[] = "REC";

// Reads `count` bytes from the current position into `out` without throwing on
// allocation failure.
enum class Fill { Ok, Error, OutOfMemory };

Fill readInto(HalFile& file, size_t count, PsramString& out) {
  out.clear();
  if (count == 0) return Fill::Ok;
  // resize() from an empty string allocates max(count, 30) + 1 bytes.
  if (!psram::canAllocate((count > 30 ? count : 30) + 1)) {
    LOG_ERR(TAG, "Out of PSRAM reading %zu bytes", count);
    return Fill::OutOfMemory;
  }
  out.resize(count);
  const int n = file.read(&out[0], count);
  if (n < 0 || static_cast<size_t>(n) != count) {
    out.clear();
    return Fill::Error;
  }
  return Fill::Ok;
}

RecordIo::ReadResult toResult(Fill f) {
  if (f == Fill::Ok) return RecordIo::ReadResult::Ok;
  return f == Fill::OutOfMemory ? RecordIo::ReadResult::OutOfMemory : RecordIo::ReadResult::Error;
}
}  // namespace

SdRecordIo& SdRecordIo::instance() {
  static SdRecordIo io;
  return io;
}

RecordIo::ReadResult SdRecordIo::readAll(const char* path, size_t cap, PsramString& out) {
  out.clear();
  if (!Storage.ready()) {
    LOG_ERR(TAG, "Storage not ready, cannot read %s", path);
    return ReadResult::Error;
  }
  if (!Storage.exists(path)) return ReadResult::Missing;
  HalFile file;
  if (!Storage.openFileForRead(TAG, path, file) || file.isDirectory()) {
    LOG_ERR(TAG, "Cannot open %s for reading", path);
    return ReadResult::Error;
  }
  const size_t size = file.size();
  if (size > cap) {
    LOG_ERR(TAG, "%s is %zu bytes, over the %zu cap", path, size, cap);
    return ReadResult::Error;
  }
  return toResult(readInto(file, size, out));
}

RecordIo::ReadResult SdRecordIo::readTail(const char* path, size_t maxBytes, PsramString& out) {
  out.clear();
  if (!Storage.ready()) {
    LOG_ERR(TAG, "Storage not ready, cannot read %s", path);
    return ReadResult::Error;
  }
  if (!Storage.exists(path)) return ReadResult::Missing;
  HalFile file;
  if (!Storage.openFileForRead(TAG, path, file) || file.isDirectory()) {
    LOG_ERR(TAG, "Cannot open %s for reading", path);
    return ReadResult::Error;
  }
  const size_t size = file.size();
  const size_t count = size < maxBytes ? size : maxBytes;
  if (!file.seekSet(size - count)) {
    LOG_ERR(TAG, "Cannot seek in %s", path);
    return ReadResult::Error;
  }
  return toResult(readInto(file, count, out));
}

bool SdRecordIo::writeFile(const char* path, std::string_view data) {
  if (!Storage.ready()) {
    LOG_ERR(TAG, "Storage not ready, %s not written", path);
    return false;
  }
  HalFile file = Storage.open(path, O_WRONLY | O_CREAT | O_TRUNC);
  if (!file) {
    LOG_ERR(TAG, "Cannot open %s for writing", path);
    return false;
  }
  const size_t written = file.write(data.data(), data.size());
  file.flush();
  if (written != data.size()) {
    LOG_ERR(TAG, "Short write to %s: %zu of %zu bytes", path, written, data.size());
    return false;
  }
  if (!file.close()) {
    LOG_ERR(TAG, "Cannot close %s after writing", path);
    return false;
  }
  return true;  // closed before the caller renames the file
}

bool SdRecordIo::rename(const char* from, const char* to) {
  // replaceFile removes the destination before it renames: with no source that would only delete it.
  if (!Storage.exists(from)) {
    LOG_ERR(TAG, "Cannot replace %s: %s is missing", to, from);
    return false;
  }
  if (Storage.replaceFile(from, to)) return true;
  LOG_ERR(TAG, "Cannot replace %s with %s", to, from);
  return false;
}

bool SdRecordIo::remove(const char* path) {
  if (!Storage.exists(path) || Storage.remove(path)) return true;
  LOG_ERR(TAG, "Cannot remove %s", path);
  return false;
}

bool SdRecordIo::appendFile(const char* path, std::string_view data) {
  if (!Storage.ready()) {
    LOG_ERR(TAG, "Storage not ready, %s not appended", path);
    return false;
  }
  HalFile file = Storage.open(path, O_WRONLY | O_CREAT | O_APPEND);
  if (!file) {
    LOG_ERR(TAG, "Cannot open %s for appending", path);
    return false;
  }
  const size_t written = file.write(data.data(), data.size());
  file.flush();
  if (written != data.size()) {
    LOG_ERR(TAG, "Short append to %s: %zu of %zu bytes", path, written, data.size());
    return false;
  }
  if (!file.close()) {
    LOG_ERR(TAG, "Cannot close %s after appending", path);
    return false;
  }
  return true;
}

RecordIo::ReadResult SdRecordIo::fileSize(const char* path, size_t& size) {
  if (!Storage.ready()) return ReadResult::Error;
  if (!Storage.exists(path)) return ReadResult::Missing;
  HalFile file = Storage.open(path, O_RDONLY);
  if (!file) {
    LOG_ERR(TAG, "Cannot open %s to read its size", path);
    return ReadResult::Error;
  }
  size = file.size();
  return ReadResult::Ok;
}

bool SdRecordIo::truncate(const char* path, size_t size) {
  HalFile file = Storage.open(path, O_WRONLY);
  if (!file) {
    LOG_ERR(TAG, "Cannot open %s to truncate it", path);
    return false;
  }
  if (file.truncate(size)) return true;
  LOG_ERR(TAG, "Cannot truncate %s to %zu bytes", path, size);
  return false;
}

bool SdRecordIo::ensureDir(const char* path) {
  if (!Storage.ready()) {
    LOG_ERR(TAG, "Storage not ready, cannot create %s", path);
    return false;
  }
  if (Storage.exists(path) || Storage.mkdir(path)) return true;
  LOG_ERR(TAG, "Cannot create %s", path);
  return false;
}

}  // namespace records
