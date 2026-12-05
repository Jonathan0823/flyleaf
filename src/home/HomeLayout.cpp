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

DeskLayout computeDeskLayout(const Box area, const int tileCount) {
  using L = DeskLayout;
  DeskLayout layout;
  layout.area = area;

  const int cardW = area.w - 2 * L::kMargin;
  const int left = area.x + L::kMargin;
  layout.divider = Box{left, area.y + 146, cardW, 2};

  // 360 + 12 + 388 at 760 wide; the book card takes its share of any other width.
  const int bookW = (cardW - L::kCardGap) * 360 / 748;
  const int pomodoroW = cardW - L::kCardGap - bookW;
  using C = CardMetrics;
  const int cardTop = area.y + L::kCardTop;
  layout.bookCard = Box{left, cardTop, bookW, C::kBookCardHeight};
  layout.bookCover = Box{left + C::kCoverInset, cardTop + C::kCoverInset, C::kCoverWidth, C::kCoverHeight};
  layout.pomodoroCard = Box{left + bookW + L::kCardGap, cardTop, pomodoroW, C::kBookCardHeight};
  // The bar's contents sit centred in the taller card, the button where the bar would put it.
  const int contentTop = cardTop + (C::kBookCardHeight - C::kPomodoroContentHeight) / 2;
  layout.pomodoroButton = Box{layout.pomodoroCard.x + pomodoroW - C::kButtonWidth - C::kButtonInset,
                              contentTop + C::kButtonInset, C::kButtonWidth, C::kButtonHeight};

  const int count = std::clamp(tileCount, 1, HomeModel::kMaxTiles);
  const int tileW = (cardW - (count - 1) * L::kTileGap) / count;
  const int tileH = std::clamp(area.h - L::kTileTop - L::kBottomMargin, L::kTileMinHeight, L::kTileMaxHeight);
  for (int i = 0; i < HomeModel::kMaxTiles; ++i) {
    layout.tiles[i] = Box{left + i * (tileW + L::kTileGap), area.y + L::kTileTop, tileW, tileH};
  }
  return layout;
}

}  // namespace homemodel
