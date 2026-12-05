#include "DeviceMode.h"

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

constexpr size_t kChecksumOffset = DeviceMode::kRecordSize - 4;

}  // namespace

ModeRequestOutcome DeviceMode::request(const DeviceModeKind mode, const bool readerOpen) {
  if (mode == activeMode) {
    hasPending = false;
    return ModeRequestOutcome::Unchanged;
  }
  if (readerOpen) {
    pendingMode = mode;
    hasPending = true;
    return ModeRequestOutcome::Deferred;
  }
  activeMode = mode;
  hasPending = false;
  return ModeRequestOutcome::Applied;
}

bool DeviceMode::onReaderClosed() {
  if (!hasPending) return false;
  hasPending = false;
  if (pendingMode == activeMode) return false;
  activeMode = pendingMode;
  return true;
}

ModeOrientation DeviceMode::effectiveUiOrientation() const {
  return activeMode == DeviceModeKind::Desk ? kDeskOrientation : ModeOrientation::Portrait;
}

ModeOrientation DeviceMode::readerOrientation(const ModeOrientation savedHandheld) const {
  return activeMode == DeviceModeKind::Desk ? kDeskOrientation : savedHandheld;
}

void DeviceMode::serialise(uint8_t (&out)[kRecordSize]) const {
  std::fill(out, out + kRecordSize, static_cast<uint8_t>(0));
  out[0] = kSchemaVersion;
  out[1] = static_cast<uint8_t>(requested());
  const uint32_t checksum = fnv1a(out, kChecksumOffset);
  for (int i = 0; i < 4; i++) out[kChecksumOffset + i] = static_cast<uint8_t>((checksum >> (8 * i)) & 0xFF);
}

bool DeviceMode::restore(const uint8_t* const data, const size_t size, DeviceMode& out) {
  out = DeviceMode();
  if (data == nullptr || size != kRecordSize || data[0] != kSchemaVersion) return false;
  uint32_t stored = 0;
  for (int i = 0; i < 4; i++) stored |= static_cast<uint32_t>(data[kChecksumOffset + i]) << (8 * i);
  if (stored != fnv1a(data, kChecksumOffset)) return false;
  if (data[1] > static_cast<uint8_t>(DeviceModeKind::Desk)) return false;
  out.activeMode = static_cast<DeviceModeKind>(data[1]);
  return true;
}
