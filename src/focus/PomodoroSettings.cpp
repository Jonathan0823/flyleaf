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

constexpr size_t kChecksumOffset = PomodoroSettings::kRecordSize - 4;
constexpr size_t kChecksumOffsetV1 = PomodoroSettings::kRecordSizeV1 - 4;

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
  selected = static_cast<uint8_t>(std::min<uint32_t>(index, kPresetCount - 1));
}

void PomodoroSettings::setWorkMinutes(const uint32_t minutes) {
  presets[std::min<size_t>(selected, kPresetCount - 1)].work = clampWork(minutes);
}

void PomodoroSettings::setBreakMinutes(const uint32_t minutes) {
  presets[std::min<size_t>(selected, kPresetCount - 1)].rest = clampBreak(minutes);
}

// Layout: [0] version, [1] sound, [2] selected, [3] repeats, then three
// little-endian work/break pairs from [4], then the checksum.
void PomodoroSettings::serialise(uint8_t (&out)[kRecordSize]) const {
  std::fill(out, out + kRecordSize, static_cast<uint8_t>(0));
  out[0] = kSchemaVersion;
  out[1] = soundOn ? 1 : 0;
  out[2] = selected;
  out[3] = soundRepeats;
  for (size_t i = 0; i < kPresetCount; i++) {
    const size_t base = 4 + i * 4;
    out[base] = static_cast<uint8_t>(presets[i].work & 0xFF);
    out[base + 1] = static_cast<uint8_t>(presets[i].work >> 8);
    out[base + 2] = static_cast<uint8_t>(presets[i].rest & 0xFF);
    out[base + 3] = static_cast<uint8_t>(presets[i].rest >> 8);
  }
  const uint32_t checksum = fnv1a(out, kChecksumOffset);
  for (int i = 0; i < 4; i++) out[kChecksumOffset + i] = static_cast<uint8_t>((checksum >> (8 * i)) & 0xFF);
}

bool PomodoroSettings::restore(const uint8_t* const data, const size_t size, PomodoroSettings& out) {
  out = PomodoroSettings();
  if (data == nullptr) return false;

  if (size == kRecordSizeV1 && data[0] == kSchemaVersionV1) {
    if (readChecksum(data, kChecksumOffsetV1) != fnv1a(data, kChecksumOffsetV1)) return false;
    if (data[1] > 1) return false;
    PomodoroSettings loaded;  // slots 2 and 3 keep their defaults
    loaded.soundOn = data[1] == 1;
    loaded.presets[0].work = clampWork(readU16(data + 2));
    loaded.presets[0].rest = clampBreak(readU16(data + 4));
    loaded.soundRepeats = data[6] == 0 ? kDefaultSoundRepeats : clampSoundRepeats(data[6]);
    out = loaded;
    return true;
  }

  if (size != kRecordSize || data[0] != kSchemaVersion) return false;
  if (readChecksum(data, kChecksumOffset) != fnv1a(data, kChecksumOffset)) return false;
  if (data[1] > 1) return false;

  PomodoroSettings loaded;
  loaded.soundOn = data[1] == 1;
  loaded.selectPreset(data[2]);
  loaded.soundRepeats = data[3] == 0 ? kDefaultSoundRepeats : clampSoundRepeats(data[3]);
  for (size_t i = 0; i < kPresetCount; i++) {
    const size_t base = 4 + i * 4;
    loaded.presets[i].work = clampWork(readU16(data + base));
    loaded.presets[i].rest = clampBreak(readU16(data + base + 2));
  }
  out = loaded;
  return true;
}
