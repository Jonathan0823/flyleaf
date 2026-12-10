#pragma once

#include <cstdint>

// Sleep screen orientation rules, free of hardware so host tests cover them.
namespace sleeporientation {

enum class Facing : uint8_t { Upright = 0, UpsideDown = 1 };

// The Sleep Screen Orientation setting. Values match the persisted setting.
enum class DefaultFacing : uint8_t { Normal = 0, UpsideDown = 1, FollowReader = 2 };

// The facing the user chose. Follow Reader matches a reader turned upside down; sleep screens stay portrait,
// so a landscape reader keeps the normal facing.
constexpr Facing preferredFacing(const uint8_t setting, const bool readerInverted) {
  switch (static_cast<DefaultFacing>(setting)) {
    case DefaultFacing::UpsideDown:
      return Facing::UpsideDown;
    case DefaultFacing::FollowReader:
      return readerInverted ? Facing::UpsideDown : Facing::Upright;
    default:
      return Facing::Upright;
  }
}

// What makes the sleeping device check its orientation. Values match the persisted setting.
enum class AutoRotate : uint8_t { Off = 0, OnButton = 1, Automatic = 2 };

// Gravity (g) along the portrait vertical axis needed to pick a facing, about 30 degrees past level.
// Nearer level (flat on a desk, held landscape) the current facing stays.
constexpr float DECIDE_G = 0.5f;

// verticalG is positive when the screen's top edge points up.
constexpr Facing decideFacing(const float verticalG, const Facing current) {
  if (verticalG >= DECIDE_G) return Facing::Upright;
  if (verticalG <= -DECIDE_G) return Facing::UpsideDown;
  return current;
}

// True when the last facing shown still counts: the default facing and Auto-Rotate mode are the ones it was
// remembered under. A change of either (device, web page or a Follow Reader flip) makes the user's choice
// start over. Every sleep checks this; only redrawable sleep screens record a new last facing, so Quick
// Resume and transparent screens draw in the last facing but leave it untouched.
constexpr bool keepsLastFacing(const Facing rememberedPreferred, const AutoRotate rememberedMode,
                               const Facing preferred, const AutoRotate mode) {
  return rememberedPreferred == preferred && rememberedMode == mode;
}

// The facing a new sleep screen draws in. last is the facing the previous sleep screen showed, valid only
// when haveLast. Off: always the default. On Button Press: the last facing, else the default (the user turns
// it from there). Automatic: a clear reading wins; an unclear (near level) or missing reading uses the last
// facing, else the default.
constexpr Facing facingForSleep(const AutoRotate mode, const Facing preferred, const bool haveLast, const Facing last,
                                const bool haveReading, const float verticalG) {
  const Facing remembered = haveLast ? last : preferred;
  if (mode == AutoRotate::OnButton) return remembered;
  if (mode != AutoRotate::Automatic) return preferred;
  return haveReading ? decideFacing(verticalG, remembered) : remembered;
}

constexpr Facing flipped(const Facing facing) {
  return facing == Facing::Upright ? Facing::UpsideDown : Facing::Upright;
}

// The facing after a check wake. On Button Press: every press turns the screen over, whatever the IMU says.
// Automatic: the IMU decides, and an unclear or missing reading keeps the current facing.
constexpr Facing facingAfterCheck(const AutoRotate mode, const Facing current, const bool haveReading,
                                  const float verticalG) {
  switch (mode) {
    case AutoRotate::OnButton:
      return flipped(current);
    case AutoRotate::Automatic:
      return haveReading ? decideFacing(verticalG, current) : current;
    default:
      return current;
  }
}

constexpr AutoRotate autoRotateFromSetting(const uint8_t value) {
  return value <= static_cast<uint8_t>(AutoRotate::Automatic) ? static_cast<AutoRotate>(value) : AutoRotate::Off;
}

}  // namespace sleeporientation
