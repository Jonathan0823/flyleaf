#include "HomeLayout.h"

#include <algorithm>

namespace homemodel {

HandheldLayout computeHandheldLayout(const Box area) {
  using L = HandheldLayout;
  HandheldLayout layout;
  layout.area = area;

  const int cardW = area.w - 2 * L::kMargin;
  const int left = area.x + L::kMargin;
  layout.divider = Box{left, area.y + 200, cardW, 2};
  layout.bookCard = Box{left, area.y + 214, cardW, 132};
  layout.bookCover = Box{left + 16, area.y + 228, 66, 104};
  layout.pomodoroBar = Box{left, area.y + 358, cardW, 112};
  layout.pomodoroButton = Box{left + cardW - 128, area.y + 382, 112, 64};

  // Tiles are 136x120 at 480 wide; a short screen squeezes their height, never below 72.
  const int tileTop = 486;
  const int tileW = (cardW - 2 * L::kTileGap) / 3;
  const int roomForTwoRows = area.h - tileTop - 16 - L::kTileGap;
  const int tileH = std::clamp(roomForTwoRows / 2, 72, 120);
  for (int i = 0; i < HomeModel::kMaxTiles; ++i) {
    const int col = i % 3;
    const int row = i / 3;
    layout.tiles[i] =
        Box{left + col * (tileW + L::kTileGap), area.y + tileTop + row * (tileH + L::kTileGap), tileW, tileH};
  }
  return layout;
}

Action hitTest(const HomeModel& model, const HandheldLayout& layout, const int x, const int y) {
  if (layout.pomodoroButton.grownBy(HandheldLayout::kButtonTouchSlop).contains(x, y) &&
      layout.pomodoroBar.contains(x, y)) {
    return Action::PomodoroPrimary;
  }
  if (layout.pomodoroBar.contains(x, y)) return Action::PomodoroOpen;
  if (layout.bookCard.contains(x, y)) return model.book.action;
  for (int i = 0; i < model.tileCount; ++i) {
    if (layout.tiles[i].contains(x, y)) return model.tiles[i].action;
  }
  return Action::None;
}

}  // namespace homemodel
