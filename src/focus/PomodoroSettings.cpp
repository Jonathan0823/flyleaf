#include "PomodoroSettings.h"

#include <algorithm>

namespace {

uint32_t fnv1a(const uint8_t* data, const size_t size) {
  uint32_t hash = 2166136261u;
  for (size_t i = 0; i < size; i++) {
    hash ^= data[i];
    hash *= 16777619u;
  }
  return hash;
}

// Older layouts restore still reads: version 1 had a single work/break pair,
// version 2 had three Presets and no count.
constexpr uint8_t kSchemaVersionV1 = 1;
constexpr size_t kRecordSizeV1 = 16;
constexpr uint8_t kSchemaVersionV2 = 2;
constexpr size_t kRecordSizeV2 = 20;
constexpr size_t kSlotsOffset = 5;
constexpr size_t kSlotsOffsetV2 = 4;
constexpr size_t kChecksumOffset = PomodoroSettings::kRecordSize - 4;

uint32_t readChecksum(const uint8_t* data, const size_t offset) {
  uint32_t stored = 0;
  for (int i = 0; i < 4; i++) stored |= static_cast<uint32_t>(data[offset + i]) << (8 * i);
  return stored;
}

uint16_t readU16(const uint8_t* data) { return static_cast<uint16_t>(data[0] | (data[1] << 8)); }

}  // namespace

uint16_t PomodoroSettings::clampWork(const uint32_t minutes) {
  return static_cast<uint16_t>(std::clamp<uint32_t>(minutes, kMinMinutes, kMaxWorkMinutes));
}

uint16_t PomodoroSettings::clampBreak(const uint32_t minutes) {
  return static_cast<uint16_t>(std::clamp<uint32_t>(minutes, kMinMinutes, kMaxBreakMinutes));
}

uint8_t PomodoroSettings::clampSoundRepeats(const uint32_t repeats) {
  return static_cast<uint8_t>(std::clamp<uint32_t>(repeats, kMinSoundRepeats, kMaxSoundRepeats));
}

void PomodoroSettings::selectPreset(const uint32_t index) {
  selected = static_cast<uint8_t>(std::min<uint32_t>(index, presetCount - 1u));
}

int PomodoroSettings::findPreset(const uint16_t work, const uint16_t rest) const {
  const Preset* const end = presets + presetCount;
  const Preset* const found =
      std::find_if(presets, end, [&](const Preset& p) { return p.workMinutes == work && p.breakMinutes == rest; });
  return found == end ? -1 : static_cast<int>(found - presets);
}

PomodoroSettings::AddResult PomodoroSettings::addPreset(const uint32_t work, const uint32_t rest) {
  if (presetCount >= kMaxPresets) return AddResult::Full;
  const uint16_t w = clampWork(work);
  const uint16_t r = clampBreak(rest);
  const int existing = findPreset(w, r);
  if (existing >= 0) {
    selected = static_cast<uint8_t>(existing);
    return AddResult::Duplicate;
  }
  presets[presetCount] = {w, r};
  selected = presetCount;
  presetCount++;
  return AddResult::Added;
}

PomodoroSettings::DeleteResult PomodoroSettings::deleteSelected() {
  if (presetCount <= 1) return DeleteResult::LastOne;
  const size_t index = std::min<size_t>(selected, presetCount - 1u);
  std::copy(presets + index + 1, presets + presetCount, presets + index);
  presets[presetCount - 1] = {0, 0};
  presetCount--;
  selected = static_cast<uint8_t>(index > 0 ? index - 1 : 0);
  return DeleteResult::Deleted;
}

PomodoroSettings::SetResult PomodoroSettings::setWorkMinutes(const uint32_t minutes) {
  Preset& active = activePreset();
  const uint16_t work = clampWork(minutes);
  if (work == active.workMinutes) return SetResult::Unchanged;
  if (findPreset(work, active.breakMinutes) >= 0) return SetResult::Duplicate;
  active.workMinutes = work;
  return SetResult::Changed;
}

PomodoroSettings::SetResult PomodoroSettings::setBreakMinutes(const uint32_t minutes) {
  Preset& active = activePreset();
  const uint16_t rest = clampBreak(minutes);
  if (rest == active.breakMinutes) return SetResult::Unchanged;
  if (findPreset(active.workMinutes, rest) >= 0) return SetResult::Duplicate;
  active.breakMinutes = rest;
  return SetResult::Changed;
}

void PomodoroSettings::clampAll() {
  presetCount = static_cast<uint8_t>(std::clamp<size_t>(presetCount, 1, kMaxPresets));
  for (size_t i = 0; i < kMaxPresets; i++) {
    if (i < presetCount) {
      presets[i].workMinutes = clampWork(presets[i].workMinutes);
      presets[i].breakMinutes = clampBreak(presets[i].breakMinutes);
    } else {
      presets[i] = {0, 0};
    }
  }
  selected = static_cast<uint8_t>(std::min<uint32_t>(selected, presetCount - 1u));
  soundRepeats = clampSoundRepeats(soundRepeats);
}

void PomodoroSettings::dropDuplicates() {
  size_t kept = 0;
  size_t newSelected = 0;
  for (size_t i = 0; i < presetCount; i++) {
    const Preset current = presets[i];
    const Preset* const keptEnd = presets + kept;
    const Preset* const same = std::find_if(static_cast<const Preset*>(presets), keptEnd, [&](const Preset& p) {
      return p.workMinutes == current.workMinutes && p.breakMinutes == current.breakMinutes;
    });
    const size_t target = same == keptEnd ? kept : static_cast<size_t>(same - presets);
    if (i == selected) newSelected = target;
    if (same == keptEnd) presets[kept++] = current;
  }
  std::fill(presets + kept, presets + kMaxPresets, Preset{0, 0});
  presetCount = static_cast<uint8_t>(kept);
  selected = static_cast<uint8_t>(newSelected);
}

// Layout: [0] version, [1] sound, [2] selected, [3] repeats, [4] Preset count,
// then six little-endian work/break pairs from [5] (unused ones zero), then
// the checksum.
void PomodoroSettings::serialise(uint8_t (&out)[kRecordSize]) const {
  std::fill(out, out + kRecordSize, static_cast<uint8_t>(0));
  out[0] = kSchemaVersion;
  out[1] = soundOn ? 1 : 0;
  out[2] = selected;
  out[3] = soundRepeats;
  out[4] = presetCount;
  for (size_t i = 0; i < kMaxPresets && i < presetCount; i++) {
    const size_t base = kSlotsOffset + i * 4;
    out[base] = static_cast<uint8_t>(presets[i].workMinutes & 0xFF);
    out[base + 1] = static_cast<uint8_t>(presets[i].workMinutes >> 8);
    out[base + 2] = static_cast<uint8_t>(presets[i].breakMinutes & 0xFF);
    out[base + 3] = static_cast<uint8_t>(presets[i].breakMinutes >> 8);
  }
  const uint32_t checksum = fnv1a(out, kChecksumOffset);
  for (int i = 0; i < 4; i++) out[kChecksumOffset + i] = static_cast<uint8_t>((checksum >> (8 * i)) & 0xFF);
}

bool PomodoroSettings::restore(const uint8_t* const data, const size_t size, PomodoroSettings& out) {
  out = PomodoroSettings();
  if (data == nullptr) return false;

  const bool isV3 = size == kRecordSize && data[0] == kSchemaVersion;
  const bool isV2 = size == kRecordSizeV2 && data[0] == kSchemaVersionV2;
  const bool isV1 = size == kRecordSizeV1 && data[0] == kSchemaVersionV1;
  if (!isV1 && !isV2 && !isV3) return false;
  if (readChecksum(data, size - 4) != fnv1a(data, size - 4)) return false;
  if (data[1] > 1) return false;
  if (isV3 && (data[4] == 0 || data[4] > kMaxPresets)) return false;

  PomodoroSettings loaded;  // a version 1 record leaves slots 2 and 3 at their defaults
  loaded.soundOn = data[1] == 1;
  uint8_t repeats = 0;
  if (isV3 || isV2) {
    loaded.selected = data[2];
    repeats = data[3];
    loaded.presetCount = isV3 ? data[4] : static_cast<uint8_t>(kDefaultPresetCount);
    const size_t slotsOffset = isV3 ? kSlotsOffset : kSlotsOffsetV2;
    for (size_t i = 0; i < loaded.presetCount; i++) {
      const size_t base = slotsOffset + i * 4;
      loaded.presets[i] = {readU16(data + base), readU16(data + base + 2)};
    }
  } else {
    loaded.presets[0] = {readU16(data + 2), readU16(data + 4)};
    repeats = data[6];
  }
  loaded.soundRepeats = repeats == 0 ? kDefaultSoundRepeats : repeats;
  loaded.clampAll();
  loaded.dropDuplicates();
  out = loaded;
  return true;
}
