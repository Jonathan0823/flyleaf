#pragma once

#include "RecordIo.h"

namespace records {

// RecordIo on the SD card through HalStorage (firmware only).
class SdRecordIo : public RecordIo {
 public:
  static SdRecordIo& instance();

  ReadResult readAll(const char* path, size_t cap, std::string& out) override;
  ReadResult readTail(const char* path, size_t maxBytes, std::string& out) override;
  bool writeFile(const char* path, const std::string& data) override;
  bool rename(const char* from, const char* to) override;
  bool remove(const char* path) override;
  bool appendFile(const char* path, const std::string& data) override;
  bool fileSize(const char* path, size_t& size) override;
  bool truncate(const char* path, size_t size) override;
  bool ensureDir(const char* path) override;
};

}  // namespace records
