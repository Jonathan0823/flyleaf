#pragma once

#include <string>

class OtaUpdater {
  bool updateAvailable = false;
  bool preRelease = false;
  std::string latestVersion;
  std::string otaUrl;
  size_t otaSize = 0;
  size_t processedSize = 0;
  size_t totalSize = 0;
  int rateLimitMinutes = 0;

 public:
  using ProgressCallback = void (*)(void* ctx);

  enum OtaUpdaterError {
    OK = 0,
    NO_UPDATE,
    HTTP_ERROR,
    JSON_PARSE_ERROR,
    UPDATE_OLDER_ERROR,
    INTERNAL_UPDATE_ERROR,
    OOM_ERROR,
    WRONG_DEVICE_ERROR,
    RATE_LIMITED,  // GitHub's anonymous API limit is used up; see getRateLimitMinutes()
  };

  size_t getOtaSize() const { return otaSize; }

  size_t getProcessedSize() const { return processedSize; }

  size_t getTotalSize() const { return totalSize; }

  OtaUpdater() = default;
  bool isUpdateNewer() const;
  const std::string& getLatestVersion() const;
  bool isPreRelease() const { return preRelease; }
  // Minutes until GitHub's API limit resets, after checkForUpdate() returned RATE_LIMITED.
  int getRateLimitMinutes() const { return rateLimitMinutes; }
  OtaUpdaterError checkForUpdate();
  OtaUpdaterError installUpdate(ProgressCallback onProgress = nullptr, void* ctx = nullptr);
};
