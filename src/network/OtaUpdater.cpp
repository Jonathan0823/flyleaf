#include "OtaUpdater.h"

// clang-format off
// HttpDownloader.h pulls Arduino/SdFat, whose macros collide with lwip's
// ip4_addr.h unless seen first. Pin this order; clang-format would otherwise sort
// the local header last and break the build.
#include "HttpDownloader.h"
#include <Logging.h>
#include <Memory.h>
#include <ReleaseJsonParser.h>
#include <ReleaseMatch.h>
#include <esp_ota_ops.h>
// clang-format on

#include <algorithm>
#include <cstring>
#include <string>

#include "CrossPointSettings.h"
#include "FirmwareBoardTag.h"
#include "FirmwareFlasher.h"
#include "FlyleafVersion.h"

namespace {

struct Candidate {
  std::string tag;
  std::string url;
  size_t size = 0;
};

// releases/latest answers 404 both when every release is a pre-release and when the repository is gone. Only a
// reachable repository makes that 404 an empty stable channel.
bool repositoryReachable() {
  const bool ok = HttpDownloader::fetchUrl(release_match::repoEndpoint(), [](const uint8_t*, size_t) { return true; });
  return ok && HttpDownloader::lastStatus() == 200;
}

// Fetches one release endpoint; fills out when it carries this board's firmware asset.
// The parser is heap-allocated (it embeds a 2 KB JSON token buffer) and freed on return.
// waitMinutes receives the minutes until GitHub's API limit resets when the fetch returns RATE_LIMITED.
OtaUpdater::OtaUpdaterError fetchCandidate(const char* releaseUrl, const bool stableChannel, Candidate& out,
                                           int& waitMinutes) {
  auto releaseParserPtr = makeUniqueNoThrow<ReleaseJsonParser>();
  if (!releaseParserPtr) {
    LOG_ERR("OTA", "OOM: release parser");
    return OtaUpdater::OOM_ERROR;
  }
  ReleaseJsonParser& releaseParser = *releaseParserPtr;
  releaseParser.setFirmwareAssetName("");
  // The board updates from flyleaf-<version>-<board>.bin (release_match::assetName).
  char assetName[64] = {};
  bool assetNameSet = false;
  // GitHub answers an exhausted anonymous limit (60 requests an hour per IP) with 403 and these headers.
  std::vector<HttpDownloader::Header> rateHeaders = {
      {"x-ratelimit-remaining", ""}, {"x-ratelimit-reset", ""}, {"date", ""}};
  HttpDownloader::FetchOptions fetchOptions;
  fetchOptions.captureHeaders = &rateHeaders;
  // Stream the release JSON straight into the parser; buffering it would add a growing allocation on top of TLS.
  const bool ok = HttpDownloader::fetchUrl(
      releaseUrl,
      [&](const uint8_t* data, size_t len) {
        size_t offset = 0;
        while (!assetNameSet && offset < len) {
          releaseParser.feed(reinterpret_cast<const char*>(data + offset), 1);
          offset++;
          if (releaseParser.foundTag()) {
            // A malformed tag leaves assetName empty, so no asset matches and the check ends as NO_UPDATE.
            if (!release_match::assetName(releaseParser.getTagName(), board_tag::boardName(), board_tag::boardNameLen(),
                                          assetName, sizeof(assetName))) {
              LOG_ERR("OTA", "Unusable release tag: %s", releaseParser.getTagName());
            }
            releaseParser.setFirmwareAssetName(assetName);
            assetNameSet = true;
          }
        }
        if (offset < len) releaseParser.feed(reinterpret_cast<const char*>(data + offset), len - offset);
        return true;
      },
      fetchOptions);
  if (!ok) {
    const auto headerOrNull = [&](const size_t i) {
      return rateHeaders[i].second.empty() ? nullptr : rateHeaders[i].second.c_str();
    };
    const int wait = release_match::rateLimitWaitMinutes(HttpDownloader::lastStatus(), headerOrNull(0), headerOrNull(1),
                                                         headerOrNull(2));
    if (wait >= 0) {
      LOG_ERR("OTA", "GitHub API rate limit reached; resets in %d min", wait);
      waitMinutes = wait;
      return OtaUpdater::RATE_LIMITED;
    }
    // releases/latest answers 404 while every release is a pre-release: nothing on that channel, not a failure.
    // A 404 from the release list means the repository is unreachable, so it stays an error.
    if (stableChannel && HttpDownloader::lastStatus() == 404 && repositoryReachable()) {
      LOG_INF("OTA", "No release at %s", releaseUrl);
      return OtaUpdater::NO_UPDATE;
    }
    LOG_ERR("OTA", "Release check fetch failed (status %d)", HttpDownloader::lastStatus());
    return OtaUpdater::HTTP_ERROR;
  }

  LOG_DBG("OTA", "Parser results: tag=%s firmware=%s", releaseParser.foundTag() ? "yes" : "no",
          releaseParser.foundFirmware() ? "yes" : "no");

  if (!releaseParser.foundTag()) {
    LOG_ERR("OTA", "No tag_name in release JSON");
    return OtaUpdater::JSON_PARSE_ERROR;
  }
  if (!releaseParser.foundFirmware()) {
    LOG_INF("OTA", "No %s asset in release %s", assetName, releaseParser.getTagName());
    return OtaUpdater::NO_UPDATE;
  }

  out.tag = releaseParser.getTagName();
  out.url = releaseParser.getFirmwareUrl();
  out.size = releaseParser.getFirmwareSize();
  return OtaUpdater::OK;
}

}  // namespace

OtaUpdater::OtaUpdaterError OtaUpdater::checkForUpdate() {
  // This project's own releases only, never upstream CrossPoint.
  LOG_DBG("OTA", "Checking for update (current: %s)", FLYLEAF_VERSION);

  rateLimitMinutes = 0;
  Candidate latest;
  const OtaUpdaterError latestRes =
      fetchCandidate(release_match::releaseEndpoint(false), /*stableChannel=*/true, latest, rateLimitMinutes);
  // The limit covers every API call from this IP, so the second channel would be refused too.
  if (latestRes == RATE_LIMITED) return RATE_LIMITED;
  Candidate newest;
  OtaUpdaterError newestRes = NO_UPDATE;
  if (SETTINGS.includePreReleases != 0) {
    // releases/latest skips pre-releases and the list is ordered by creation, so check both.
    // A rate-limited pre-release request falls through like any failed channel: a newer stable release still
    // wins, and with nothing newer the incomplete check reports RATE_LIMITED below.
    newestRes = fetchCandidate(release_match::releaseEndpoint(true), /*stableChannel=*/false, newest, rateLimitMinutes);
  }

  const bool haveLatest = latestRes == OK;
  const bool haveNewest = newestRes == OK;
  if (!haveLatest && !haveNewest) {
    return (newestRes != OK && newestRes != NO_UPDATE) ? newestRes : latestRes;
  }

  const int pick = release_match::pickNewer(haveLatest ? latest.tag.c_str() : nullptr,
                                            haveNewest ? newest.tag.c_str() : nullptr, FLYLEAF_VERSION);
  if (pick < 0) {
    // Nothing newer among what was fetched: a failed channel makes the check incomplete, so report its error
    // instead of "no update".
    if (latestRes != OK && latestRes != NO_UPDATE) return latestRes;
    if (newestRes != OK && newestRes != NO_UPDATE) return newestRes;
  }
  // Nothing newer: keep a candidate so the caller reports "no update" rather than an error.
  const Candidate& chosen = pick == 1 || (pick < 0 && !haveLatest) ? newest : latest;

  latestVersion = chosen.tag;
  preRelease = release_match::isPreRelease(chosen.tag.c_str());
  otaUrl = chosen.url;
  otaSize = chosen.size;
  totalSize = otaSize;
  updateAvailable = true;

  LOG_DBG("OTA", "Found update: tag=%s size=%zu", latestVersion.c_str(), otaSize);
  LOG_DBG("OTA", "Firmware URL: %s", otaUrl.c_str());
  return OK;
}

bool OtaUpdater::isUpdateNewer() const {
  if (!updateAvailable) return false;
  return release_match::isNewer(latestVersion.c_str(), FLYLEAF_VERSION);
}

const std::string& OtaUpdater::getLatestVersion() const { return latestVersion; }

OtaUpdater::OtaUpdaterError OtaUpdater::installUpdate(ProgressCallback onProgress, void* ctx) {
  if (!isUpdateNewer()) {
    return UPDATE_OLDER_ERROR;
  }

  // esp_https_ota is hardwired to esp-tls/mbedTLS, whose precompiled build on this
  // package can't negotiate TLS 1.3 (see SecureClient.h). Drive the OTA partition
  // ourselves and stream the firmware through HttpDownloader, which runs over
  // wolfSSL when FREEINK_NET_WOLFSSL is set, reusing its redirect handling for the
  // GitHub -> CDN hop.
  const esp_partition_t* updatePartition = esp_ota_get_next_update_partition(nullptr);
  if (!updatePartition) {
    LOG_ERR("OTA", "No OTA partition available");
    return INTERNAL_UPDATE_ERROR;
  }

  esp_ota_handle_t otaHandle = 0;
  esp_err_t esp_err = esp_ota_begin(updatePartition, OTA_SIZE_UNKNOWN, &otaHandle);
  if (esp_err != ESP_OK) {
    LOG_ERR("OTA", "esp_ota_begin failed: %s", esp_err_to_name(esp_err));
    return INTERNAL_UPDATE_ERROR;
  }

  processedSize = 0;
  int lastReportedPct = -1;
  bool flashOk = true;
  // The image streams in chunks; only the first bytes carry the header. Buffer
  // the first 14 bytes so we can read chip_id (esp_image_header_t offset 12)
  // and reject a wrong-MCU image before it overwrites the OTA partition.
  uint8_t hdr[14];
  size_t hdrLen = 0;
  bool wrongChip = false;
  // All S3 boards share a chip_id, so also scan the stream for the embedded
  // board tag (FirmwareBoardTag.h). An untagged image passes; a tag naming a
  // different board aborts the download. The wrong image may partially land in
  // the inactive OTA slot, but esp_ota_abort() below means it never becomes
  // the boot target.
  board_tag::Scanner tagScanner;
  const bool fetchOk = HttpDownloader::fetchUrl(otaUrl, [&](const uint8_t* data, size_t len) {
    if (hdrLen < sizeof(hdr)) {
      const size_t take = std::min(len, sizeof(hdr) - hdrLen);
      std::memcpy(hdr + hdrLen, data, take);
      hdrLen += take;
      if (hdrLen == sizeof(hdr)) {
        uint16_t imageChip;
        std::memcpy(&imageChip, hdr + 12, sizeof(imageChip));
        const uint16_t deviceChip = firmware_flash::runningPartitionChipId();
        if (deviceChip != 0xFFFF && imageChip != deviceChip) {
          LOG_ERR("OTA", "wrong chip: image=0x%04X device=0x%04X", imageChip, deviceChip);
          wrongChip = true;
          return false;  // abort the transfer
        }
      }
    }
    tagScanner.feed(data, len);
    if (tagScanner.mismatch()) {
      LOG_ERR("OTA", "wrong board: image=%s device=%.*s", tagScanner.foundName(),
              static_cast<int>(board_tag::boardNameLen()), board_tag::boardName());
      return false;  // abort the transfer
    }
    if (esp_ota_write(otaHandle, data, len) != ESP_OK) {
      flashOk = false;
      return false;  // abort the transfer
    }
    processedSize += len;
    // Fire the callback only on whole-percent change. Per-chunk updates wake the
    // render task, whose framebuffer work contends with TLS on the internal arena,
    // and e-ink can't repaint faster than a percent tick anyway.
    if (onProgress && totalSize > 0) {
      const int pct = static_cast<int>(static_cast<uint64_t>(processedSize) * 100 / totalSize);
      if (pct != lastReportedPct) {
        lastReportedPct = pct;
        onProgress(ctx);
      }
    }
    return true;
  });

  if (wrongChip || tagScanner.mismatch()) {
    LOG_ERR("OTA", "Firmware install aborted: wrong device");
    esp_ota_abort(otaHandle);
    return WRONG_DEVICE_ERROR;
  }

  if (!fetchOk || !flashOk) {
    LOG_ERR("OTA", "Firmware install failed (%s)", flashOk ? "download" : "flash write");
    esp_ota_abort(otaHandle);
    return flashOk ? HTTP_ERROR : INTERNAL_UPDATE_ERROR;
  }

  esp_err = esp_ota_end(otaHandle);  // verifies the written image
  if (esp_err != ESP_OK) {
    LOG_ERR("OTA", "esp_ota_end failed: %s", esp_err_to_name(esp_err));
    return INTERNAL_UPDATE_ERROR;
  }

  esp_err = esp_ota_set_boot_partition(updatePartition);
  if (esp_err != ESP_OK) {
    LOG_ERR("OTA", "esp_ota_set_boot_partition failed: %s", esp_err_to_name(esp_err));
    return INTERNAL_UPDATE_ERROR;
  }

  LOG_INF("OTA", "Update completed");
  return OK;
}
