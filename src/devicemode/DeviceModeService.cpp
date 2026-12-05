#include "DeviceModeService.h"

#include <HalStorage.h>
#include <Logging.h>

#include "CrossPointSettings.h"

DeviceModeService DeviceModeService::instance;

static_assert(static_cast<uint8_t>(ModeOrientation::Portrait) == CrossPointSettings::PORTRAIT);
static_assert(static_cast<uint8_t>(ModeOrientation::LandscapeClockwise) == CrossPointSettings::LANDSCAPE_CW);
static_assert(static_cast<uint8_t>(ModeOrientation::PortraitInverted) == CrossPointSettings::INVERTED);
static_assert(static_cast<uint8_t>(ModeOrientation::LandscapeCounterClockwise) == CrossPointSettings::LANDSCAPE_CCW);

namespace {
constexpr char MODE_FILE[] = "/.crosspoint/device_mode.bin";
constexpr char MODE_TMP_FILE[] = "/.crosspoint/device_mode.bin.tmp";

// Writes via a temp file and rename so a power cut never leaves a torn record.
bool writeAtomic(const uint8_t* const data, const size_t size) {
  if (!Storage.ready()) {
    LOG_ERR("DMD", "Storage not ready, device mode not saved");
    return false;
  }
  HalFile file;
  if (!Storage.openFileForWrite("DMD", MODE_TMP_FILE, file)) {
    LOG_ERR("DMD", "Cannot open %s for writing", MODE_TMP_FILE);
    return false;
  }
  const size_t written = file.write(data, size);
  file.close();
  if (written != size) {
    LOG_ERR("DMD", "Short write to %s: %zu of %zu bytes", MODE_TMP_FILE, written, size);
    Storage.remove(MODE_TMP_FILE);
    return false;
  }
  if (!Storage.replaceFile(MODE_TMP_FILE, MODE_FILE)) {
    LOG_ERR("DMD", "Cannot replace %s", MODE_FILE);
    Storage.remove(MODE_TMP_FILE);
    return false;
  }
  return true;
}
}  // namespace

void DeviceModeService::save() const {
  uint8_t record[DeviceMode::kRecordSize];
  state.serialise(record);
  writeAtomic(record, sizeof(record));  // failure is logged; the in-memory mode keeps working
}

void DeviceModeService::restore() {
  readerOpen = false;
  HalFile file;
  if (!Storage.openFileForRead("DMD", MODE_FILE, file)) {
    LOG_DBG("DMD", "No saved device mode, using Handheld");
    state = DeviceMode();
    return;
  }
  uint8_t record[DeviceMode::kRecordSize + 1];
  const int size = file.read(record, sizeof(record));
  file.close();
  if (size <= 0 || !DeviceMode::restore(record, static_cast<size_t>(size), state)) {
    LOG_ERR("DMD", "Device mode record unreadable, using Handheld");
  }
}

ModeRequestOutcome DeviceModeService::setMode(const DeviceModeKind mode) {
  const DeviceModeKind before = state.requested();
  const ModeRequestOutcome outcome = state.request(mode, readerOpen);
  if (state.requested() != before || outcome == ModeRequestOutcome::Applied) {
    changeCount++;
    save();
  }
  return outcome;
}

ModeRequestOutcome DeviceModeService::toggle() {
  return setMode(state.requested() == DeviceModeKind::Desk ? DeviceModeKind::Handheld : DeviceModeKind::Desk);
}

bool DeviceModeService::onReaderClosed() {
  readerOpen = false;
  const bool changed = state.onReaderClosed();
  if (changed) changeCount++;  // the record already holds this value (it stores requested())
  return changed;
}
