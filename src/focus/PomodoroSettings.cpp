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

void PomodoroSettings::serialise(uint8_t (&out)[kRecordSize]) const {
  std::fill(out, out + kRecordSize, static_cast<uint8_t>(0));
  out[0] = kSchemaVersion;
  out[1] = soundOn ? 1 : 0;
  out[2] = static_cast<uint8_t>(workMinutes & 0xFF);
  out[3] = static_cast<uint8_t>(workMinutes >> 8);
  out[4] = static_cast<uint8_t>(breakMinutes & 0xFF);
  out[5] = static_cast<uint8_t>(breakMinutes >> 8);
  out[6] = soundRepeats;
  const uint32_t checksum = fnv1a(out, kChecksumOffset);
  for (int i = 0; i < 4; i++) out[kChecksumOffset + i] = static_cast<uint8_t>((checksum >> (8 * i)) & 0xFF);
}

bool PomodoroSettings::restore(const uint8_t* const data, const size_t size, PomodoroSettings& out) {
  out = PomodoroSettings();
  if (data == nullptr || size != kRecordSize || data[0] != kSchemaVersion) return false;
  uint32_t stored = 0;
  for (int i = 0; i < 4; i++) stored |= static_cast<uint32_t>(data[kChecksumOffset + i]) << (8 * i);
  if (stored != fnv1a(data, kChecksumOffset)) return false;
  if (data[1] > 1) return false;

  PomodoroSettings loaded;
  loaded.soundOn = data[1] == 1;
  loaded.workMinutes = clampWork(static_cast<uint32_t>(data[2] | (data[3] << 8)));
  loaded.breakMinutes = clampBreak(static_cast<uint32_t>(data[4] | (data[5] << 8)));
  loaded.soundRepeats = data[6] == 0 ? kDefaultSoundRepeats : clampSoundRepeats(data[6]);
  out = loaded;
  return true;
}
