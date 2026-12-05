#pragma once

#include <cstddef>
#include <cstdint>

// Pure focus-session rules: one run of work and break phases. Bounded scalar
// state only; time is always passed in as a UTC epoch in seconds, and no
// allocation, I/O, clock or hardware call happens here.
class FocusSession {
 public:
  enum class Phase : uint8_t { Idle, Work, Break };
  // Idle sessions report AwaitingNext; check phase() first.
  enum class Status : uint8_t { Running, Paused, AwaitingNext };
  enum class Event : uint8_t { None, WorkEnded, BreakEnded };

  struct EventResult {
    Event event = Event::None;
    // True when the end was detected more than kLateGraceSeconds after it
    // happened (device slept) or the phase was skipped. Late events must not cue.
    bool late = false;
  };

  static constexpr uint16_t kDefaultWorkMinutes = 25;
  static constexpr uint16_t kDefaultBreakMinutes = 5;
  static constexpr uint16_t kMinMinutes = 1;
  static constexpr uint16_t kMaxWorkMinutes = 120;
  static constexpr uint16_t kMaxBreakMinutes = 60;
  static constexpr int64_t kLateGraceSeconds = 60;

  static constexpr uint8_t kSchemaVersion = 1;
  static constexpr size_t kRecordSize = 32;

  // Lengths apply to phases started afterwards; clamped to their limits.
  void setLengths(uint32_t workMinutes, uint32_t breakMinutes);
  uint16_t workMinutes() const { return workMin; }
  uint16_t breakMinutes() const { return breakMin; }
  // Length of the active phase, which may predate the current lengths; 0 when idle.
  uint32_t phaseLengthSeconds() const { return phaseSeconds; }

  // Commands. Each is ignored when it does not apply to the current state.
  void startWork(int64_t now);
  void pause(int64_t now);
  void resume(int64_t now);
  // Ends the current (running or paused) phase now. The returned event is
  // always flagged late so a skip never plays the cue.
  EventResult skip(int64_t now);
  void stop();
  void startNext(int64_t now);

  // At most one event per call; also re-anchors a running phase when the clock
  // jumped backwards so it never exceeds its length.
  EventResult advance(int64_t now);

  Phase phase() const { return currentPhase; }
  Status status() const { return currentStatus; }
  bool isRunning() const { return currentPhase != Phase::Idle && currentStatus == Status::Running; }
  uint16_t completedWork() const { return completed; }
  // Running: when the phase ends. AwaitingNext: when it ended. Otherwise 0.
  int64_t endTime() const { return (currentStatus == Status::Paused || currentPhase == Phase::Idle) ? 0 : endEpoch; }
  // Always within [0, phase length].
  int64_t remainingSeconds(int64_t now) const;

  // Fixed-size record with schema version and checksum.
  void serialise(uint8_t (&out)[kRecordSize]) const;
  // On any failure the session is reset to Idle with default lengths and false is returned.
  bool restore(const uint8_t* data, size_t size);

 private:
  static uint16_t clampMinutes(uint32_t minutes, uint16_t maxMinutes);
  EventResult endPhase(int64_t endedAt, bool late);

  int64_t endEpoch = 0;  // Running: end; AwaitingNext: ended at
  uint32_t phaseSeconds = 0;
  uint32_t pausedRemaining = 0;
  uint16_t workMin = kDefaultWorkMinutes;
  uint16_t breakMin = kDefaultBreakMinutes;
  uint16_t completed = 0;
  Phase currentPhase = Phase::Idle;
  Status currentStatus = Status::AwaitingNext;
};
