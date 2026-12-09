#include "HomeLayout.h"

#include <algorithm>

namespace homemodel {

HandheldLayout computeHandheldLayout(const Box area) {
  using L = HandheldLayout;
  HandheldLayout layout;
  layout.area = area;

  const int cardW = area.w - 2 * L::kMargin;
  const int left = area.x + L::kMargin;
  using C = CardMetrics;
  layout.modeIcon = Box{area.x + area.w - L::kModeIconRight - L::kModeIconSize, area.y + L::kModeIconTop,
                        L::kModeIconSize, L::kModeIconSize};
  layout.modeTouch = layout.modeIcon.grownBy(L::kModeTouchSlop);
  layout.divider = Box{left, area.y + L::kDividerTop, cardW, L::kDividerHeight};
  layout.bookCard = Box{left, area.y + L::kBookCardTop, cardW, C::kBookCardHeight};
  layout.bookCover = Box{left + C::kCoverInset, layout.bookCard.y + C::kCoverInset, C::kCoverWidth, C::kCoverHeight};
  layout.pomodoroBar = Box{left, area.y + L::kPomodoroTop, cardW, C::kPomodoroContentHeight};
  layout.pomodoroButton = Box{left + cardW - C::kButtonWidth - C::kButtonInset, layout.pomodoroBar.y + C::kButtonInset,
                              C::kButtonWidth, C::kButtonHeight};

  // Tiles are 136x150 at 480 wide. The two rows get whatever height is left below the Pomodoro bar:
  // up to kTileMaxHeight, shrinking on a short area rather than running past its bottom.
  const int tileTop = L::kPomodoroTop + C::kPomodoroContentHeight + L::kSectionGap;
  const int tileW = (cardW - (L::kTileColumns - 1) * L::kTileGap) / L::kTileColumns;
  const int roomForRows = area.h - tileTop - L::kBottomMargin - (L::kTileRows - 1) * L::kTileGap;
  const int tileH = std::clamp(roomForRows / L::kTileRows, 0, L::kTileMaxHeight);
  for (int i = 0; i < HomeModel::kMaxTiles; ++i) {
    const int col = i % L::kTileColumns;
    const int row = i / L::kTileColumns;
    // Even a row that starts below a very short area stays inside it (as a zero-height box).
    const int y = std::min(area.y + tileTop + row * (tileH + L::kTileGap), area.y + area.h);
    layout.tiles[i] = Box{left + col * (tileW + L::kTileGap), y, tileW, std::min(tileH, area.y + area.h - y)};
  }
  return layout;
}

DeskLayout computeDeskLayout(const Box area) {
  using L = DeskLayout;
  DeskLayout layout;
  layout.area = area;
  layout.left = area.x + L::kMargin;
  const int right = area.x + area.w - L::kMargin;

  layout.homeIcon = Box{layout.left, area.y + L::kHomeIconTop, L::kHomeIconSize, L::kHomeIconSize};
  layout.homeTouch = layout.homeIcon.grownBy(L::kHomeTouchSlop);

  const int columnX = right - L::kColumnWidth;
  const int bottom = area.y + area.h - L::kBottom;
  const int top = bottom - L::kColumnHeight;
  layout.rule = Box{columnX - L::kRuleGap, top, L::kRuleWidth, L::kColumnHeight};
  layout.pomodoro = Box{columnX, top, L::kColumnWidth, L::kPomodoroHeight};
  layout.reading = Box{columnX, top + L::kReadingTop, L::kColumnWidth, L::kReadingHeight};
  layout.hint = Box{columnX, top + L::kHintTop, L::kColumnWidth, L::kHintHeight};
  layout.expenses = Box{columnX, top - L::kExpensesGap - L::kExpensesHeight, L::kColumnWidth, L::kExpensesHeight};
  layout.todayLabel = Box{columnX, layout.reading.y, L::kColumnWidth, L::kTodayLabelHeight};
  for (int i = 0; i < HomeModel::kDeskTasks; ++i) {
    const int y = layout.todayLabel.y + L::kTodayLabelHeight + i * L::kTaskRowHeight;
    layout.taskRow[i] = Box{columnX, y, L::kColumnWidth, L::kTaskRowHeight};
    layout.taskCheck[i] = Box{columnX, y, L::kTaskCheckWidth, L::kTaskRowHeight};
    layout.taskTitle[i] = Box{columnX + L::kTaskCheckWidth, y, L::kColumnWidth - L::kTaskCheckWidth, L::kTaskRowHeight};
  }

  layout.clockBaseline = bottom - L::kClockLift;
  layout.dateBaseline = layout.clockBaseline - L::kClockDigitHeight - L::kDateGap;
  layout.weekdayBaseline = layout.dateBaseline - L::kWeekdayStep;
  return layout;
}

}  // namespace homemodel
