#pragma once

#include "RecordIo.h"

namespace records {

// RecordIo on the SD card through HalStorage (firmware only).
class SdRecordIo : public RecordIo {
 public:
  static SdRecordIo& instance();

  ReadResult readAll(const char* path, size_t cap, PsramString& out) override;
  ReadResult readTail(const char* path, size_t maxBytes, PsramString& out) override;
  bool writeFile(const char* path, std::string_view data) override;
  bool rename(const char* from, const char* to) override;
  bool remove(const char* path) override;
  bool appendFile(const char* path, std::string_view data) override;
  ReadResult fileSize(const char* path, size_t& size) override;
  bool truncate(const char* path, size_t size) override;
  bool ensureDir(const char* path) override;
};

}  // namespace records
