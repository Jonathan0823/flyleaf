#pragma once

#include <cstddef>
#include <cstdint>

// Pure Pomodoro settings: one to six Presets (no two alike) with one selected,
// plus the sound settings shared by all Presets. Stored in Flyleaf's own file.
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
  static constexpr size_t kMaxPresets = 6;
  static constexpr size_t kDefaultPresetCount = 3;

  static constexpr uint8_t kSchemaVersion = 3;
  static constexpr size_t kRecordSize = 33;

  enum class AddResult : uint8_t {
    Added,      // appended and selected
    Duplicate,  // the matching Preset is selected instead, nothing added
    Full,       // already at kMaxPresets, nothing changed
  };

  enum class DeleteResult : uint8_t {
    Deleted,  // the selected Preset is gone; the one above (or the new first) is selected
    LastOne,  // only one Preset left, nothing changed
  };

  enum class SetResult : uint8_t {
    Changed,    // the selected Preset has the new length
    Unchanged,  // the (clamped) length equals the current one
    Duplicate,  // refused: another Preset already has that pair, nothing changed
  };

  struct Preset {
    uint16_t workMinutes;
    uint16_t breakMinutes;
    bool operator==(const Preset&) const = default;
  };

  // Defaults: 25/5, 50/10 and 90/15, with the first selected. Only the first
  // presetCount entries are in use; the rest stay zero.
  Preset presets[kMaxPresets] = {{25, 5}, {50, 10}, {90, 15}};
  uint8_t presetCount = static_cast<uint8_t>(kDefaultPresetCount);
  uint8_t selected = 0;
  bool soundOn = true;
  // Kept while sound is off, so turning it back on restores the last choice.
  uint8_t soundRepeats = kDefaultSoundRepeats;

  // Effective lengths: those of the selected Preset.
  uint16_t workMinutes() const { return activePreset().workMinutes; }
  uint16_t breakMinutes() const { return activePreset().breakMinutes; }

  // An out-of-range index selects the last Preset.
  void selectPreset(uint32_t index);
  // Index of the Preset with exactly these lengths, or -1.
  int findPreset(uint16_t work, uint16_t breakMinutes) const;
  // Appends a Preset (lengths clamped) and selects it. If the pair already
  // exists that Preset is selected instead; at kMaxPresets nothing changes.
  AddResult addPreset(uint32_t work, uint32_t breakMinutes);
  // Removes the selected Preset and selects the one above it (the new first if
  // the first was removed). With one Preset left nothing changes.
  DeleteResult deleteSelected();
  // Edit the selected Preset only, clamped to the length limits. An edit that
  // would match another Preset is refused and the Preset keeps its lengths.
  SetResult setWorkMinutes(uint32_t minutes);
  SetResult setBreakMinutes(uint32_t minutes);

  // Clamps every field into its valid range: all Preset lengths, the count,
  // the selection and the repeat count. Never drops a Preset (see dropDuplicates).
  void clampAll();
  // Removes later Presets that equal an earlier one, keeping the selection on
  // the same lengths. Only a damaged or hand-edited record can need this.
  void dropDuplicates();

  static uint16_t clampWork(uint32_t minutes);
  static uint16_t clampBreak(uint32_t minutes);
  static uint8_t clampSoundRepeats(uint32_t repeats);

  // Fixed-size record with schema version and checksum.
  void serialise(uint8_t (&out)[kRecordSize]) const;
  // Reads a version 3 record, a version 2 one (three Presets) or a version 1
  // one (its lengths become the selected first Preset). Out-of-range values are clamped; a record whose
  // repeat count byte is 0 gets the default count. On any failure out is reset
  // to the defaults and false is returned.
  static bool restore(const uint8_t* data, size_t size, PomodoroSettings& out);

 private:
  // The selected Preset; an out-of-range index reads as the last one.
  const Preset& activePreset() const { return presets[selected < presetCount ? selected : presetCount - 1]; }
  Preset& activePreset() { return presets[selected < presetCount ? selected : presetCount - 1]; }
  // Replaces the selected Preset with the (already clamped) candidate unless it is the same or another Preset has it.
  SetResult applyEdit(const Preset& candidate);
};
