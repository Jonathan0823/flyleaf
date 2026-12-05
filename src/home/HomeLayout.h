#pragma once

#include <array>

#include "HomeModel.h"

// Pure geometry of the handheld Home (the 480x800 restyle mockup, measured to the pixel). Everything is anchored to the
// content area's top-left and the columns stretch with its width. No firmware headers.
namespace homemodel {

struct Box {
  int x = 0;
  int y = 0;
  int w = 0;
  int h = 0;
  Box grownBy(const int d) const { return Box{x - d, y - d, w + 2 * d, h + 2 * d}; }
};

// Shared by both forms: the book card's cover and the Pomodoro bar's contents are drawn the same way.
struct CardMetrics {
  static constexpr int kBookCardHeight = 124;
  static constexpr int kCoverInset = 16;  // inside the book card, both ways
  static constexpr int kCoverWidth = 64;
  static constexpr int kCoverHeight = 92;
  static constexpr int kPomodoroContentHeight = 74;  // the handheld bar's height; the desk card centres it
  static constexpr int kButtonWidth = 100;
  static constexpr int kButtonHeight = 42;
  static constexpr int kButtonInset = 16;         // from the Pomodoro content's top and right edges
  static constexpr int kTileContentHeight = 150;  // tile icon and label are placed in a box this tall
};

struct HandheldLayout {
  static constexpr int kMargin = 24;   // side margin of every card
  static constexpr int kTileGap = 12;  // between tiles, both ways
  static constexpr int kCardRadius = 12;
  static constexpr int kButtonRadius = 10;
  static constexpr int kButtonTouchSlop = 8;  // the Pomodoro button's touch box is a little larger than drawn

  // Vertical positions, relative to the area's top. The tile rows follow the Pomodoro bar.
  static constexpr int kDividerTop = 152;
  static constexpr int kDividerHeight = 2;
  static constexpr int kBookCardTop = 172;
  static constexpr int kPomodoroTop = 310;
  static constexpr int kSectionGap = 14;  // Pomodoro bar to the tile rows
  static constexpr int kTileColumns = 3;
  static constexpr int kTileRows = 2;
  static constexpr int kTileMaxHeight = 150;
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

// Desk Home (design D2, the approved mockup in issue #41): an 800x480 landscape screen,
// anchored to the content area's top-left like the handheld one. A top band (clock, battery, date),
// the book card and the Pomodoro widget side by side, then one row of tiles.
struct DeskLayout {
  static constexpr int kMargin = 20;
  static constexpr int kCardTop = 164;  // book card and Pomodoro card, relative to the area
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

// tileCount is the model's tile count: the row splits the width evenly between that many tiles.
DeskLayout computeDeskLayout(Box area, int tileCount);

}  // namespace homemodel
