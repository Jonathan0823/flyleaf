#include "ReaderSession.h"

#include <algorithm>

namespace {
constexpr uint32_t MIN_DWELL_SECONDS = 2;
constexpr uint32_t MAX_DWELL_SECONDS = 1800;
constexpr uint16_t MAX_RECORD_PAGES = 65535;
}  // namespace

uint16_t ReaderSession::clampProgress(const int progressBp) {
  return static_cast<uint16_t>(std::clamp(progressBp, 0, 10000));
}

void ReaderSession::noteTurn(const bool forward, const bool succeeded) {
  pendingForward = forward && succeeded;
  pendingSucceeded = succeeded;
}

void ReaderSession::onRenderComplete(const uint32_t monotonicMs, const int64_t trustedEpoch, const int progressBp) {
  const uint16_t progress = clampProgress(progressBp);
  if (hasAnchor && anchorEpoch > 0 && pendingSucceeded) {
    const uint32_t elapsedSeconds = (monotonicMs - anchorMs) / 1000;
    recSeconds += std::min(elapsedSeconds, kRecordIdleCapSeconds);
    if (recPages < MAX_RECORD_PAGES) ++recPages;
  }
  if (!hasAnchor && trustedEpoch > 0 && recStart == 0) {
    recStart = trustedEpoch;
    recStartBp = progress;
  }
  recEndBp = progress;
  if (pendingForward && hasAnchor && anchorEpoch > 0) {
    const uint32_t elapsedSeconds = (monotonicMs - anchorMs) / 1000;
    if (elapsedSeconds >= MIN_DWELL_SECONDS) {
      const uint32_t contribution = std::min(elapsedSeconds, MAX_DWELL_SECONDS);
      if (duration == 0) {
        startEpoch = anchorEpoch;
        startProgress = anchorProgress;
        endProgress = anchorProgress;
      }
      duration += contribution;
      endProgress = std::max(endProgress, progress);
    }
  }

  anchorMs = monotonicMs;
  anchorEpoch = trustedEpoch;
  anchorProgress = progress;
  hasAnchor = true;
  pendingForward = false;
  pendingSucceeded = false;
}

void ReaderSession::endSession(const uint32_t monotonicMs) {
  if (!hasAnchor || anchorEpoch <= 0 || recStart == 0) return;
  const uint32_t tail = std::min((monotonicMs - anchorMs) / 1000, kRecordIdleCapSeconds);
  recSeconds += tail;
  recEnd = anchorEpoch + tail;
  hasAnchor = false;  // a second call adds nothing
}

void ReaderSession::reset() {
  anchorMs = 0;
  anchorEpoch = 0;
  startEpoch = 0;
  duration = 0;
  anchorProgress = 0;
  startProgress = 0;
  endProgress = 0;
  recStart = 0;
  recEnd = 0;
  recSeconds = 0;
  recPages = 0;
  recStartBp = 0;
  recEndBp = 0;
  hasAnchor = false;
  pendingForward = false;
  pendingSucceeded = false;
}
