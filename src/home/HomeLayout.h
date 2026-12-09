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
  // The mode icon in the header's top right corner, above the clock line: as small as the desk Home's icon (50%).
  static constexpr int kModeIconSize = 24;  // the 48 px design box at 50%, as DeskLayout::kHomeIconSize
  static constexpr int kModeIconTop = 20;
  static constexpr int kModeIconRight = 24;  // from the area's right edge, the cards' margin
  static constexpr int kModeTouchSlop = 10;  // a 44 px touch box around the small icon

  Box area;       // the content area everything is laid out in
  Box modeIcon;   // where the mode icon is drawn
  Box modeTouch;  // its touch box
  Box divider;    // thin rule under the date
  Box bookCard;
  Box bookCover;  // inside bookCard
  Box pomodoroBar;
  Box pomodoroButton;
  std::array<Box, HomeModel::kMaxTiles> tiles{};
};

// Desk Home (design M2, issue #52): an 800x480 landscape screen. The Home icon and the battery on top; the
// weekday, date and a large clock bottom-left; one info column at the right behind a thin rule: the Pomodoro block,
// its command button right under it (so the button reads as the timer's, not the book's), then the reading block.
// Vertical positions hang from the area's bottom, so a shorter area keeps the bottom margin and only shrinks the empty
// space above.
struct DeskLayout {
  static constexpr int kMargin = 40;
  static constexpr int kStatusBaseline = 46;  // battery percent, from the area's top
  static constexpr int kHomeIconTop = 28;
  static constexpr int kHomeIconSize = 24;  // the 48 px design box at 50%
  static constexpr int kHomeTouchSlop = 10;
  static constexpr int kColumnWidth = 250;
  static constexpr int kRuleGap = 30;  // rule to the column's text
  static constexpr int kRuleWidth = 2;
  static constexpr int kBottom = 28;           // the rule's and reading block's bottom, from the area's bottom
  static constexpr int kColumnHeight = 292;    // rule height; the column's blocks share it
  static constexpr int kPomodoroHeight = 104;  // label, minutes, bar, end time
  static constexpr int kHintTop = 110;         // from the column's top: right under the Pomodoro block
  static constexpr int kHintHeight = 38;
  static constexpr int kReadingTop = 166;  // from the column's top; ends at the column's bottom
  static constexpr int kReadingHeight = 126;
  // The Today block shares the reading block's place: a label, then up to two tap-sized Task rows.
  static constexpr int kTodayLabelHeight = 26;
  static constexpr int kTaskRowHeight = 48;     // touch boxes are at least 40 px tall
  static constexpr int kTaskCheckWidth = 56;    // the checkbox's touch box, at the row's left
  static constexpr int kExpensesHeight = 40;    // the Expenses link above the column (a touch box, no tile)
  static constexpr int kExpensesGap = 8;        // link bottom to the column's top
  static constexpr int kClockLift = 10;         // clock baseline above the column's bottom
  static constexpr int kClockDigitHeight = 74;  // CLOCK_50_FONT_ID's digits
  static constexpr int kDateGap = 26;           // clock top to the date's baseline
  static constexpr int kWeekdayStep = 28;       // date baseline to the weekday's baseline

  Box area;
  Box homeIcon;   // where the icon is drawn
  Box homeTouch;  // the icon's touch box
  Box rule;
  Box pomodoro;    // opens the Pomodoro screen
  Box reading;     // opens the book (or the Library); the Today block takes the same place
  Box todayLabel;  // the Today block's label: opens the Today screen
  std::array<Box, HomeModel::kDeskTasks> taskRow;    // a Task's whole row
  std::array<Box, HomeModel::kDeskTasks> taskCheck;  // inside the row: ticks the Task
  std::array<Box, HomeModel::kDeskTasks> taskTitle;  // inside the row: opens the Today screen
  Box expenses;                                      // text link above the column: opens the Expenses screen
  Box hint;                                          // runs the Pomodoro command
  int left = 0;                                      // x of the weekday, date and clock
  int clockBaseline = 0;
  int dateBaseline = 0;
  int weekdayBaseline = 0;
};

// area is the drawable content area (screen minus bezel insets), in logical coordinates. Every box is
// derived from it and none leaves it vertically: when the area is too short for two full tile rows the
// rows shrink (below kTileMinHeight tiles are cramped, but never overflow).
HandheldLayout computeHandheldLayout(Box area);

DeskLayout computeDeskLayout(Box area);

}  // namespace homemodel
