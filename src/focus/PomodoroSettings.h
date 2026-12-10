#pragma once

#include <cstddef>
#include <cstdint>

// Pure Pomodoro settings: three Presets (a work and a break length each) with
// one selected, the sound switch and how many times the phase-end cue repeats.
// Sound is shared by all Presets. Owned by Flyleaf and stored in their own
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
  static constexpr size_t kPresetCount = 3;

  static constexpr uint8_t kSchemaVersion = 2;
  static constexpr size_t kRecordSize = 20;

  struct Preset {
    uint16_t workMinutes;
    uint16_t breakMinutes;
  };

  // Defaults: 25/5, 50/10 and 90/15, with the first selected.
  Preset presets[kPresetCount] = {{25, 5}, {50, 10}, {90, 15}};
  uint8_t selected = 0;
  bool soundOn = true;
  // Kept while sound is off, so turning it back on restores the last choice.
  uint8_t soundRepeats = kDefaultSoundRepeats;

  // Effective lengths: those of the selected Preset.
  uint16_t workMinutes() const { return activePreset().workMinutes; }
  uint16_t breakMinutes() const { return activePreset().breakMinutes; }

  // An out-of-range index selects the last Preset.
  void selectPreset(uint32_t index);
  // Edit the selected Preset only, clamped to the length limits.
  void setWorkMinutes(uint32_t minutes);
  void setBreakMinutes(uint32_t minutes);

  // Clamps every field into its valid range: all Preset lengths, the selection
  // and the repeat count.
  void clampAll();

  static uint16_t clampWork(uint32_t minutes);
  static uint16_t clampBreak(uint32_t minutes);
  static uint8_t clampSoundRepeats(uint32_t repeats);

  // Fixed-size record with schema version and checksum.
  void serialise(uint8_t (&out)[kRecordSize]) const;
  // Reads a version 2 record, or a version 1 one (its lengths become the
  // selected first Preset). Out-of-range values are clamped; a record whose
  // repeat count byte is 0 gets the default count. On any failure out is reset
  // to the defaults and false is returned.
  static bool restore(const uint8_t* data, size_t size, PomodoroSettings& out);

 private:
  // The selected Preset; an out-of-range index reads as the last one.
  const Preset& activePreset() const { return presets[selected < kPresetCount ? selected : kPresetCount - 1]; }
  Preset& activePreset() { return presets[selected < kPresetCount ? selected : kPresetCount - 1]; }
};
