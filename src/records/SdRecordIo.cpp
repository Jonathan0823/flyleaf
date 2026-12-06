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
  if (!Storage.ready()) return ReadResult::Error;
  if (!Storage.exists(path)) return ReadResult::Missing;
  HalFile file;
  if (!Storage.openFileForRead(TAG, path, file) || file.isDirectory()) return ReadResult::Error;
  const size_t size = file.size();
  if (size > cap) {
    LOG_ERR(TAG, "%s is %zu bytes, over the %zu cap", path, size, cap);
    return ReadResult::Error;
  }
  return toResult(readInto(file, size, out));
}

RecordIo::ReadResult SdRecordIo::readTail(const char* path, size_t maxBytes, PsramString& out) {
  out.clear();
  if (!Storage.ready()) return ReadResult::Error;
  if (!Storage.exists(path)) return ReadResult::Missing;
  HalFile file;
  if (!Storage.openFileForRead(TAG, path, file) || file.isDirectory()) return ReadResult::Error;
  const size_t size = file.size();
  const size_t count = size < maxBytes ? size : maxBytes;
  if (!file.seekSet(size - count)) return ReadResult::Error;
  return toResult(readInto(file, count, out));
}

bool SdRecordIo::writeFile(const char* path, std::string_view data) {
  if (!Storage.ready()) return false;
  HalFile file = Storage.open(path, O_WRONLY | O_CREAT | O_TRUNC);
  if (!file) return false;
  const size_t written = file.write(data.data(), data.size());
  file.flush();
  file.close();
  return written == data.size();
}

bool SdRecordIo::rename(const char* from, const char* to) { return Storage.replaceFile(from, to); }

bool SdRecordIo::remove(const char* path) { return !Storage.exists(path) || Storage.remove(path); }

bool SdRecordIo::appendFile(const char* path, std::string_view data) {
  if (!Storage.ready()) return false;
  HalFile file = Storage.open(path, O_WRONLY | O_CREAT | O_APPEND);
  if (!file) return false;
  const size_t written = file.write(data.data(), data.size());
  file.flush();
  file.close();
  return written == data.size();
}

bool SdRecordIo::fileSize(const char* path, size_t& size) {
  if (!Storage.ready() || !Storage.exists(path)) return false;
  HalFile file = Storage.open(path, O_RDONLY);
  if (!file) return false;
  size = file.size();
  return true;
}

bool SdRecordIo::truncate(const char* path, size_t size) {
  HalFile file = Storage.open(path, O_WRONLY);
  if (!file) return false;
  const bool ok = file.truncate(size);
  file.close();
  return ok;
}

bool SdRecordIo::ensureDir(const char* path) {
  if (!Storage.ready()) return false;
  return Storage.exists(path) || Storage.mkdir(path);
}

}  // namespace records
