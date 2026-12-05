#pragma once

#include <array>

#include "HomeModel.h"

// Pure geometry of the handheld Home (design B, docs/design/home-mockups/round2/handheld-B-*.svg)
// and its touch hit-testing. The mockups are 480x800; everything is anchored to the content area's
// top-left and the columns stretch with its width. No firmware headers.
namespace homemodel {

struct Box {
  int x = 0;
  int y = 0;
  int w = 0;
  int h = 0;
  bool contains(const int px, const int py) const { return px >= x && px < x + w && py >= y && py < y + h; }
  Box grownBy(const int d) const { return Box{x - d, y - d, w + 2 * d, h + 2 * d}; }
};

struct HandheldLayout {
  static constexpr int kMargin = 20;     // side margin of every card
  static constexpr int kTileGap = 16;    // between tiles, both ways
  static constexpr int kCardRadius = 12;
  static constexpr int kButtonRadius = 10;
  static constexpr int kButtonTouchSlop = 8;  // the Pomodoro button's touch box is a little larger than drawn

  Box area;         // the content area everything is laid out in
  Box divider;      // thin rule under the date
  Box bookCard;
  Box bookCover;    // inside bookCard
  Box pomodoroBar;
  Box pomodoroButton;
  std::array<Box, HomeModel::kMaxTiles> tiles{};
};

// area is the drawable content area (screen minus bezel insets), in logical coordinates.
HandheldLayout computeHandheldLayout(Box area);

// The element under a touch, or Action::None. The Pomodoro button wins over the bar around it.
Action hitTest(const HomeModel& model, const HandheldLayout& layout, int x, int y);

}  // namespace homemodel
