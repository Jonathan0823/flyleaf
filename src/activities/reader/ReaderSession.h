#pragma once

#include <cstdint>

// Fixed-scalar active-reading summary. The owner reports turn outcomes before
// render and completed pages after render; no allocation or I/O occurs here.
class ReaderSession {
 public:
  void noteTurn(bool forward, bool succeeded);
  void onRenderComplete(uint32_t monotonicMs, int64_t trustedEpoch, int progressBp);
  void reset();

  // Reading Session record (issue #59), kept beside the plugin-event summary above. Time counts only up to
  // kRecordIdleCapSeconds after a page turn (only turns move that anchor); pages count forward turns only; endSession()
  // adds the tail after the last render, capped the same. Call endSession() once, when the book closes or the device
  // sleeps, before reading the record* values.
  static constexpr uint32_t kRecordIdleCapSeconds = 300;
  static constexpr uint32_t kRecordMinSeconds = 60;
  void endSession(uint32_t monotonicMs);
  bool isRecordWorthy() const { return recStart > 0 && recSeconds >= kRecordMinSeconds && recEnd > recStart; }
  int64_t recordStart() const { return recStart; }
  int64_t recordEnd() const { return recEnd; }
  uint32_t recordSeconds() const { return recSeconds; }
  uint16_t recordPages() const { return recPages; }
  uint16_t recordStartBp() const { return recStartBp; }
  uint16_t recordEndBp() const { return recEndBp; }
  // True only when this session moved forward to the end: reopening a book that already sits at its end does
  // not finish it again.
  bool finishedBook(bool atEndOfBook) const { return atEndOfBook && recEndBp > recStartBp; }

  bool isEmitWorthy() const { return startEpoch > 0 && duration >= 10 && endTime() > startEpoch; }
  int64_t startTime() const { return startEpoch; }
  int64_t endTime() const { return startEpoch > 0 ? startEpoch + duration : 0; }
  uint32_t durationSeconds() const { return duration; }
  uint16_t startProgressBp() const { return startProgress; }
  uint16_t endProgressBp() const { return endProgress; }

 private:
  static uint16_t clampProgress(int progressBp);

  uint32_t anchorMs = 0;
  int64_t anchorEpoch = 0;
  int64_t startEpoch = 0;
  uint32_t duration = 0;
  uint16_t anchorProgress = 0;
  uint16_t startProgress = 0;
  uint16_t endProgress = 0;
  int64_t recStart = 0;
  int64_t recEnd = 0;
  uint32_t recSeconds = 0;
  uint32_t recRemainderMs = 0;  // under a second, carried to the next page turn
  uint16_t recPages = 0;
  uint16_t recStartBp = 0;
  uint16_t recEndBp = 0;
  uint32_t recAnchorMs = 0;  // moved only by page turns, so menus and relayouts do not drop reading time
  int64_t recAnchorEpoch = 0;
  bool recHasAnchor = false;
  bool hasAnchor = false;
  bool pendingForward = false;
  bool pendingSucceeded = false;
};
