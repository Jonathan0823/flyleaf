#include <gtest/gtest.h>

#include "home/HomeLayout.h"

using namespace homemodel;

namespace {
HandheldLayout sticky() { return computeHandheldLayout(Box{0, 0, 480, 800}); }
}  // namespace

// Coordinates measured from the 480x800 restyle mockup.
TEST(HomeLayoutTest, MatchesTheApprovedMockupAt480x800) {
  const auto l = sticky();
  EXPECT_EQ(l.divider.x, 24);
  EXPECT_EQ(l.divider.y, 152);
  EXPECT_EQ(l.divider.w, 432);
  EXPECT_EQ(l.divider.h, 2);
  EXPECT_EQ(l.bookCard.x, 24);
  EXPECT_EQ(l.bookCard.y, 172);
  EXPECT_EQ(l.bookCard.w, 432);
  EXPECT_EQ(l.bookCard.h, 124);
  EXPECT_EQ(l.bookCover.x, 40);
  EXPECT_EQ(l.bookCover.y, 188);
  EXPECT_EQ(l.bookCover.w, 64);
  EXPECT_EQ(l.bookCover.h, 92);
  EXPECT_EQ(l.pomodoroBar.x, 24);
  EXPECT_EQ(l.pomodoroBar.y, 310);
  EXPECT_EQ(l.pomodoroBar.w, 432);
  EXPECT_EQ(l.pomodoroBar.h, 74);
  EXPECT_EQ(l.pomodoroButton.x, 340);
  EXPECT_EQ(l.pomodoroButton.y, 326);
  EXPECT_EQ(l.pomodoroButton.w, 100);
  EXPECT_EQ(l.pomodoroButton.h, 42);
  const int xs[3] = {24, 172, 320};
  const int ys[2] = {398, 560};
  for (int i = 0; i < 6; ++i) {
    EXPECT_EQ(l.tiles[i].x, xs[i % 3]) << i;
    EXPECT_EQ(l.tiles[i].y, ys[i / 3]) << i;
    EXPECT_EQ(l.tiles[i].w, 136) << i;
    EXPECT_EQ(l.tiles[i].h, 150) << i;
  }
}

TEST(HomeLayoutTest, EverythingFitsInsideTheContentArea) {
  const auto l = sticky();
  for (const auto& t : l.tiles) {
    EXPECT_LE(t.x + t.w, 480 - HandheldLayout::kMargin);
    EXPECT_LE(t.y + t.h, 800);
  }
}

TEST(HomeLayoutTest, ShortScreenSqueezesTilesButKeepsThemOnScreen) {
  const auto l = computeHandheldLayout(Box{0, 0, 480, 660});
  EXPECT_LT(l.tiles[3].h, 150);
  EXPECT_LE(l.tiles[3].y + l.tiles[3].h, 660);
}

TEST(HomeLayoutTest, TilesNeverOverflowAShortArea) {
  // 480 high leaves 480 - 398 - 16 = 66 for two rows and their gap: the rows shrink below the 72 minimum.
  for (const int y : {0, 6}) {
    for (const int h : {800, 720, 662, 600, 480, 420}) {
      const auto l = computeHandheldLayout(Box{0, y, 480, h});
      for (int i = 0; i < HomeModel::kMaxTiles; ++i) {
        EXPECT_GE(l.tiles[i].h, 0) << h << " tile " << i;
        EXPECT_LE(l.tiles[i].y + l.tiles[i].h, y + h) << h << " tile " << i;
      }
    }
  }
  const auto l = computeHandheldLayout(Box{0, 0, 480, 480});
  EXPECT_LT(l.tiles[0].h, HandheldLayout::kTileMinHeight);
  EXPECT_EQ(l.tiles[0].y, 398);
  EXPECT_EQ(l.tiles[3].y, l.tiles[0].y + l.tiles[0].h + HandheldLayout::kTileGap);
}

TEST(HomeLayoutTest, TileRowsStartBelowThePomodoroBarOnAnyArea) {
  const auto l = computeHandheldLayout(Box{0, 0, 480, 600});
  EXPECT_EQ(l.tiles[0].y, l.pomodoroBar.y + l.pomodoroBar.h + HandheldLayout::kSectionGap);
}

TEST(HomeLayoutTest, ContentAreaOffsetMovesEverything) {
  const auto base = sticky();
  const auto shifted = computeHandheldLayout(Box{10, 6, 480, 800});
  EXPECT_EQ(shifted.bookCard.x, base.bookCard.x + 10);
  EXPECT_EQ(shifted.tiles[5].y, base.tiles[5].y + 6);
}

TEST(HomeLayoutTest, ButtonTouchBoxGrowsByTheSlopButStaysInsideTheBar) {
  const auto l = sticky();
  const Box touch = l.pomodoroButton.grownBy(HandheldLayout::kButtonTouchSlop);
  EXPECT_EQ(touch.w, l.pomodoroButton.w + 2 * HandheldLayout::kButtonTouchSlop);
  EXPECT_GE(touch.x, l.pomodoroBar.x);
  EXPECT_GE(touch.y, l.pomodoroBar.y);
  EXPECT_LE(touch.x + touch.w, l.pomodoroBar.x + l.pomodoroBar.w);
  EXPECT_LE(touch.y + touch.h, l.pomodoroBar.y + l.pomodoroBar.h);
}

// ---- desk Home (D2) ----
// Coordinates from the approved mockup in issue #41 (800x480).

namespace {
DeskLayout desk(int tiles = 5) { return computeDeskLayout(Box{0, 0, 800, 480}, tiles); }
}  // namespace

TEST(DeskLayoutTest, MatchesTheApprovedMockupAt800x480) {
  const auto l = desk();
  EXPECT_EQ(l.divider.x, 20);
  EXPECT_EQ(l.divider.y, 146);
  EXPECT_EQ(l.divider.w, 760);
  EXPECT_EQ(l.bookCard.x, 20);
  EXPECT_EQ(l.bookCard.y, 164);
  EXPECT_EQ(l.bookCard.w, 360);
  EXPECT_EQ(l.bookCard.h, 124);
  EXPECT_EQ(l.bookCover.x, 36);
  EXPECT_EQ(l.bookCover.y, 180);
  EXPECT_EQ(l.bookCover.w, 64);
  EXPECT_EQ(l.bookCover.h, 92);
  EXPECT_EQ(l.pomodoroCard.x, 392);
  EXPECT_EQ(l.pomodoroCard.y, 164);
  EXPECT_EQ(l.pomodoroCard.w, 388);
  EXPECT_EQ(l.pomodoroCard.h, 124);
  // The handheld bar's 74 px of contents, centred: the button sits 16 px into them.
  EXPECT_EQ(l.pomodoroButton.x, 664);
  EXPECT_EQ(l.pomodoroButton.y, 205);
  EXPECT_EQ(l.pomodoroButton.w, 100);
  EXPECT_EQ(l.pomodoroButton.h, 42);
  const int xs[5] = {20, 174, 328, 482, 636};
  for (int i = 0; i < 5; ++i) {
    EXPECT_EQ(l.tiles[i].x, xs[i]) << i;
    EXPECT_EQ(l.tiles[i].y, 308) << i;
    EXPECT_EQ(l.tiles[i].w, 143) << i;
    EXPECT_EQ(l.tiles[i].h, 152) << i;
  }
}

TEST(DeskLayoutTest, EverythingFitsInsideTheScreenWithFiveOrSixTiles) {
  for (const int n : {5, 6}) {
    const auto l = desk(n);
    for (int i = 0; i < n; ++i) {
      EXPECT_LE(l.tiles[i].x + l.tiles[i].w, 800 - DeskLayout::kMargin) << n << ":" << i;
      EXPECT_LE(l.tiles[i].y + l.tiles[i].h, 480) << n << ":" << i;
      if (i > 0) EXPECT_GE(l.tiles[i].x, l.tiles[i - 1].x + l.tiles[i - 1].w + DeskLayout::kTileGap) << n << ":" << i;
    }
  }
  EXPECT_EQ(desk().pomodoroCard.x + desk().pomodoroCard.w, 780);
}

TEST(DeskLayoutTest, ShortContentAreaSqueezesTilesButKeepsThemOnScreen) {
  const auto l = computeDeskLayout(Box{0, 0, 800, 440}, 5);
  EXPECT_LT(l.tiles[0].h, 152);
  EXPECT_LE(l.tiles[0].y + l.tiles[0].h, 440);
}

TEST(DeskLayoutTest, ContentAreaOffsetMovesEverything) {
  const auto base = desk();
  const auto shifted = computeDeskLayout(Box{6, 4, 800, 480}, 5);
  EXPECT_EQ(shifted.bookCard.x, base.bookCard.x + 6);
  EXPECT_EQ(shifted.tiles[4].y, base.tiles[4].y + 4);
  EXPECT_EQ(shifted.pomodoroButton.x, base.pomodoroButton.x + 6);
}

TEST(DeskLayoutTest, PomodoroButtonTouchBoxGrowsByTheSlopButStaysInsideTheCard) {
  const auto l = desk();
  const Box touch = l.pomodoroButton.grownBy(DeskLayout::kButtonTouchSlop);
  EXPECT_GE(touch.x, l.pomodoroCard.x);
  EXPECT_GE(touch.y, l.pomodoroCard.y);
  EXPECT_LE(touch.x + touch.w, l.pomodoroCard.x + l.pomodoroCard.w);
  EXPECT_LE(touch.y + touch.h, l.pomodoroCard.y + l.pomodoroCard.h);
}
