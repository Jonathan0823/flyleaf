#pragma once

#include <cstddef>
#include <cstdint>

// Pure device mode: Handheld (portrait UI, the owner's reading orientation) or Desk
// (Landscape CCW everywhere, buttons on top). Owns the pending-switch rule and the
// versioned record. No I/O and no firmware headers; DeviceModeService does the I/O.
enum class DeviceModeKind : uint8_t { Handheld = 0, Desk = 1 };

// Same numeric values as CrossPointSettings orientation (PORTRAIT, LANDSCAPE_CW, INVERTED,
// LANDSCAPE_CCW); DeviceModeService static_asserts this.
enum class ModeOrientation : uint8_t {
  Portrait = 0,
  LandscapeClockwise = 1,
  PortraitInverted = 2,
  LandscapeCounterClockwise = 3,
};

enum class ModeRequestOutcome : uint8_t {
  Applied,    // the active mode changed now
  Deferred,   // a book is open: the switch waits for onReaderClosed()
  Unchanged,  // already the requested mode; any pending switch was dropped
};

class DeviceMode {
 public:
  static constexpr uint8_t kSchemaVersion = 1;
  static constexpr size_t kRecordSize = 8;
  static constexpr ModeOrientation kDeskOrientation = ModeOrientation::LandscapeCounterClockwise;

  // The mode in force now.
  DeviceModeKind active() const { return activeMode; }
  // What the owner last asked for: the pending mode if a switch is waiting, else the active mode.
  // Labels, the Settings row and the saved record all follow this value.
  DeviceModeKind requested() const { return hasPending ? pendingMode : activeMode; }
  bool isDeferred() const { return hasPending; }

  ModeRequestOutcome request(DeviceModeKind mode, bool readerOpen);
  // Applies a deferred switch. Returns true when the active mode changed.
  bool onReaderClosed();

  ModeOrientation effectiveUiOrientation() const;
  // Handheld: the owner's saved reading orientation (returned as is, never modified). Desk: Landscape CCW.
  ModeOrientation readerOrientation(ModeOrientation savedHandheld) const;

  // Fixed-size record with schema version and checksum. Stores requested(): the owner's intent
  // survives a restart even when the switch was still waiting for the reader to close.
  void serialise(uint8_t (&out)[kRecordSize]) const;
  // On any failure (size, unknown version, bad checksum, bad value) out is reset to Handheld
  // with nothing pending and false is returned.
  static bool restore(const uint8_t* data, size_t size, DeviceMode& out);

 private:
  DeviceModeKind activeMode = DeviceModeKind::Handheld;
  DeviceModeKind pendingMode = DeviceModeKind::Handheld;
  bool hasPending = false;
};
