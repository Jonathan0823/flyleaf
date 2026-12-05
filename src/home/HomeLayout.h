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
  static constexpr int kMargin = 20;   // side margin of every card
  static constexpr int kTileGap = 16;  // between tiles, both ways
  static constexpr int kCardRadius = 12;
  static constexpr int kButtonRadius = 10;
  static constexpr int kButtonTouchSlop = 8;  // the Pomodoro button's touch box is a little larger than drawn

  // Vertical positions, relative to the area's top. The tile rows follow the Pomodoro bar.
  static constexpr int kDividerTop = 200;
  static constexpr int kDividerHeight = 2;
  static constexpr int kBookCardTop = 214;
  static constexpr int kBookCardHeight = 132;
  static constexpr int kCoverInsetX = 16;  // inside the book card
  static constexpr int kCoverInsetY = 14;
  static constexpr int kCoverWidth = 66;
  static constexpr int kCoverHeight = 104;
  static constexpr int kPomodoroTop = 358;
  static constexpr int kPomodoroHeight = 112;
  static constexpr int kButtonWidth = 112;
  static constexpr int kButtonHeight = 64;
  static constexpr int kButtonInsetRight = 16;  // inside the Pomodoro bar
  static constexpr int kButtonInsetTop = 24;
  static constexpr int kSectionGap = 16;  // Pomodoro bar to the tile rows
  static constexpr int kTileColumns = 3;
  static constexpr int kTileRows = 2;
  static constexpr int kTileMaxHeight = 120;
  static constexpr int kTileMinHeight = 72;  // below this the label no longer fits; shrinking continues anyway
  static constexpr int kBottomMargin = 16;

  Box area;     // the content area everything is laid out in
  Box divider;  // thin rule under the date
  Box bookCard;
  Box bookCover;  // inside bookCard
  Box pomodoroBar;
  Box pomodoroButton;
  std::array<Box, HomeModel::kMaxTiles> tiles{};
};

// Desk Home (design D2, docs/design/home-mockups/round3/desk-D2-*.svg): an 800x480 landscape screen,
// anchored to the content area's top-left like the handheld one. A top band (clock, battery, date),
// the book card and the Pomodoro widget side by side, then one row of tiles.
struct DeskLayout {
  static constexpr int kMargin = 20;
  static constexpr int kCardGap = 12;   // between the book card and the Pomodoro widget
  static constexpr int kTileGap = 11;   // between tiles
  static constexpr int kTileTop = 308;  // tile row top, relative to the area
  static constexpr int kTileMaxHeight = 152;
  static constexpr int kTileMinHeight = 72;
  static constexpr int kBottomMargin = 20;
  static constexpr int kCardRadius = 12;  // the desk's own, equal to the handheld's today
  static constexpr int kButtonRadius = 10;
  static constexpr int kButtonTouchSlop = 8;

  Box area;
  Box divider;  // thin rule under the top band
  Box bookCard;
  Box bookCover;  // inside bookCard
  Box pomodoroCard;
  Box pomodoroButton;  // inside pomodoroCard
  std::array<Box, HomeModel::kMaxTiles> tiles{};
};

// area is the drawable content area (screen minus bezel insets), in logical coordinates. Every box is
// derived from it and none leaves it vertically: when the area is too short for two full tile rows the
// rows shrink (below kTileMinHeight tiles are cramped, but never overflow).
HandheldLayout computeHandheldLayout(Box area);

// The element under a touch, or Action::None. The Pomodoro button wins over the bar around it.
Action hitTest(const HomeModel& model, const HandheldLayout& layout, int x, int y);

// tileCount is the model's tile count: the row splits the width evenly between that many tiles.
DeskLayout computeDeskLayout(Box area, int tileCount);

// Same rules as the handheld hit test. The dimmed Tasks tile and gaps hit nothing.
Action hitTest(const HomeModel& model, const DeskLayout& layout, int x, int y);

}  // namespace homemodel
