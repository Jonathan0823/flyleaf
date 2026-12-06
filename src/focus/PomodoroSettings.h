#pragma once

#include <cstddef>
#include <cstdint>

// Pure Pomodoro settings: work and break lengths, the sound switch and how many
// times the phase-end cue repeats. Owned by Flyleaf and stored in their own
// small file, apart from the inherited settings.
// No I/O here; FocusService reads and writes the record.
struct PomodoroSettings {
  static constexpr uint16_t kDefaultWorkMinutes = 25;
  static constexpr uint16_t kDefaultBreakMinutes = 5;
  static constexpr uint16_t kMinMinutes = 1;
  static constexpr uint16_t kMaxWorkMinutes = 120;
  static constexpr uint16_t kMaxBreakMinutes = 60;
  static constexpr uint8_t kDefaultSoundRepeats = 3;
  static constexpr uint8_t kMinSoundRepeats = 1;
  static constexpr uint8_t kMaxSoundRepeats = 10;

  static constexpr uint8_t kSchemaVersion = 1;
  static constexpr size_t kRecordSize = 16;

  uint16_t workMinutes = kDefaultWorkMinutes;
  uint16_t breakMinutes = kDefaultBreakMinutes;
  bool soundOn = true;
  // Kept while sound is off, so turning it back on restores the last choice.
  uint8_t soundRepeats = kDefaultSoundRepeats;

  static uint16_t clampWork(uint32_t minutes);
  static uint16_t clampBreak(uint32_t minutes);
  static uint8_t clampSoundRepeats(uint32_t repeats);

  // Fixed-size record with schema version and checksum.
  void serialise(uint8_t (&out)[kRecordSize]) const;
  // Out-of-range values in a valid record are clamped; a record written before
  // the repeat count existed (byte 6 is 0) gets the default count. On any
  // failure out is reset to the defaults and false is returned.
  static bool restore(const uint8_t* data, size_t size, PomodoroSettings& out);
};
