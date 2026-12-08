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

// The facing a new sleep screen draws in: the user's default, unless an auto mode has a clear reading.
constexpr Facing facingForSleep(const AutoRotate mode, const Facing preferred, const bool haveReading,
                                const float verticalG) {
  if (mode == AutoRotate::Off || !haveReading) return preferred;
  return decideFacing(verticalG, preferred);
}

constexpr AutoRotate autoRotateFromSetting(const uint8_t value) {
  return value <= static_cast<uint8_t>(AutoRotate::Automatic) ? static_cast<AutoRotate>(value) : AutoRotate::Off;
}

}  // namespace sleeporientation
