#pragma once

#include "DeviceMode.h"

// Firmware-wide owner of the one DeviceMode: loads and saves the Flyleaf-owned file
// /.crosspoint/device_mode.bin (not part of the CrossPoint settings struct). The Settings
// row and the Home menu entry both go through this class.
class DeviceModeService {
 public:
  static DeviceModeService& getInstance() { return instance; }

  // Boot: loads the saved mode. A missing, corrupt or unknown-version file means Handheld.
  void restore();

  // The reader activity reports open/closed (ticket D07 reader slice); defaults to closed.
  void setReaderOpen(bool open) { readerOpen = open; }
  // Reader closed: clears the open flag and applies a deferred switch. True when the mode changed.
  bool onReaderClosed();

  // Writes the mode (applies now or defers while a book is open) and saves it. A failed save is
  // logged; the in-memory mode still works.
  ModeRequestOutcome setMode(DeviceModeKind mode);
  // Switches to the other mode than requested().
  ModeRequestOutcome toggle();

  DeviceModeKind active() const { return state.active(); }
  DeviceModeKind requested() const { return state.requested(); }
  bool isDesk() const { return state.active() == DeviceModeKind::Desk; }
  bool isDeferred() const { return state.isDeferred(); }
  // Bumped on every change of the requested or active mode so screens know when to redraw.
  uint32_t revision() const { return changeCount; }

  // Values are CrossPointSettings orientation constants (PORTRAIT ... LANDSCAPE_CCW).
  uint8_t uiOrientation() const { return static_cast<uint8_t>(state.effectiveUiOrientation()); }
  uint8_t readerOrientation(uint8_t savedHandheld) const {
    return static_cast<uint8_t>(state.readerOrientation(static_cast<ModeOrientation>(savedHandheld)));
  }

  // The renderer orientation for non-reader screens follows active(). The mode applies its UI
  // orientation once per change of active(); devicemodeui:: does the rendering side.
  bool uiOrientationPending() const { return uiAppliedFor != state.active(); }
  void markUiOrientationApplied() { uiAppliedFor = state.active(); }

 private:
  static DeviceModeService instance;

  DeviceMode state;
  DeviceModeKind uiAppliedFor = DeviceModeKind::Handheld;  // the renderer boots in portrait
  bool readerOpen = false;
  uint32_t changeCount = 0;

  void save() const;
};

#define DEVICE_MODE DeviceModeService::getInstance()
