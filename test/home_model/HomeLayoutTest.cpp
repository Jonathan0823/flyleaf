#include <gtest/gtest.h>

#include "home/HomeLayout.h"

using namespace homemodel;

namespace {
HandheldLayout sticky() { return computeHandheldLayout(Box{0, 0, 480, 800}); }
}  // namespace

// Coordinates from docs/design/home-mockups/round2/handheld-B-widgets-book.svg.
TEST(HomeLayoutTest, MatchesTheApprovedMockupAt480x800) {
  const auto l = sticky();
  EXPECT_EQ(l.bookCard.x, 20);
  EXPECT_EQ(l.bookCard.y, 214);
  EXPECT_EQ(l.bookCard.w, 440);
  EXPECT_EQ(l.bookCard.h, 132);
  EXPECT_EQ(l.bookCover.x, 36);
  EXPECT_EQ(l.bookCover.y, 228);
  EXPECT_EQ(l.bookCover.w, 66);
  EXPECT_EQ(l.bookCover.h, 104);
  EXPECT_EQ(l.pomodoroBar.y, 358);
  EXPECT_EQ(l.pomodoroBar.h, 112);
  EXPECT_EQ(l.pomodoroButton.x, 332);
  EXPECT_EQ(l.pomodoroButton.y, 382);
  EXPECT_EQ(l.pomodoroButton.w, 112);
  EXPECT_EQ(l.pomodoroButton.h, 64);
  const int xs[3] = {20, 172, 324};
  const int ys[2] = {486, 622};
  for (int i = 0; i < 6; ++i) {
    EXPECT_EQ(l.tiles[i].x, xs[i % 3]) << i;
    EXPECT_EQ(l.tiles[i].y, ys[i / 3]) << i;
    EXPECT_EQ(l.tiles[i].w, 136) << i;
    EXPECT_EQ(l.tiles[i].h, 120) << i;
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
  const auto l = computeHandheldLayout(Box{0, 0, 480, 720});
  EXPECT_LT(l.tiles[3].h, 120);
  EXPECT_LE(l.tiles[3].y + l.tiles[3].h, 720);
}

TEST(HomeLayoutTest, TilesNeverOverflowAShortArea) {
  // 560 high leaves 560 - 486 - 16 = 58 for two rows and their gap: the rows shrink, never reaching the old 72 minimum.
  for (const int y : {0, 6}) {
    for (const int h : {800, 720, 662, 600, 560, 500}) {
      const auto l = computeHandheldLayout(Box{0, y, 480, h});
      for (int i = 0; i < HomeModel::kMaxTiles; ++i) {
        EXPECT_GE(l.tiles[i].h, 0) << h << " tile " << i;
        EXPECT_LE(l.tiles[i].y + l.tiles[i].h, y + h) << h << " tile " << i;
      }
    }
  }
  const auto l = computeHandheldLayout(Box{0, 0, 480, 560});
  EXPECT_LT(l.tiles[0].h, HandheldLayout::kTileMinHeight);
  EXPECT_EQ(l.tiles[0].y, 486);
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

TEST(HomeLayoutTest, EveryTileTheBookCardAndThePomodoroButtonAreTappable) {
  Inputs in = Inputs{};
  in.book.present = true;
  in.hasOpds = true;
  const auto m = buildHandheld(in);
  const auto l = sticky();
  for (int i = 0; i < m.tileCount; ++i) {
    const Box& t = l.tiles[i];
    EXPECT_EQ(hitTest(m, l, t.x + t.w / 2, t.y + t.h / 2), m.tiles[i].action) << i;
    EXPECT_EQ(hitTest(m, l, t.x + 1, t.y + 1), m.tiles[i].action) << i;
  }
  EXPECT_EQ(hitTest(m, l, 240, 280), Action::OpenBook);
  EXPECT_EQ(hitTest(m, l, 388, 414), Action::PomodoroPrimary);
}

TEST(HomeLayoutTest, NoBookCardTapChoosesABook) {
  const auto m = buildHandheld(Inputs{});
  EXPECT_EQ(hitTest(m, sticky(), 240, 280), Action::ChooseBook);
}

TEST(HomeLayoutTest, PomodoroBarOutsideTheButtonOpensThePomodoroScreen) {
  const auto m = buildHandheld(Inputs{});
  EXPECT_EQ(hitTest(m, sticky(), 120, 414), Action::PomodoroOpen);
}

TEST(HomeLayoutTest, ButtonTouchBoxIsSlightlyLargerThanDrawnButNeverLeavesTheBar) {
  const auto m = buildHandheld(Inputs{});
  const auto l = sticky();
  EXPECT_EQ(hitTest(m, l, l.pomodoroButton.x - 4, l.pomodoroButton.y + 10), Action::PomodoroPrimary);
  EXPECT_EQ(hitTest(m, l, l.pomodoroButton.x - 20, l.pomodoroButton.y + 10), Action::PomodoroOpen);
}

TEST(HomeLayoutTest, EmptyLibrarySlotAndGapsHitNothing) {
  const auto m = buildHandheld(Inputs{});  // five tiles: the sixth cell is empty
  const auto l = sticky();
  EXPECT_EQ(hitTest(m, l, l.tiles[5].x + 10, l.tiles[5].y + 10), Action::None);
  EXPECT_EQ(hitTest(m, l, 100, 100), Action::None);  // the clock
  EXPECT_EQ(hitTest(m, l, 164, 540), Action::None);  // gap between tiles
  EXPECT_EQ(hitTest(m, l, 240, 780), Action::None);  // below the tiles
}

// ---- desk Home (D2) ----
// Coordinates from docs/design/home-mockups/round3/desk-D2-*.svg (800x480).

namespace {
DeskLayout desk(int tiles = 5) { return computeDeskLayout(Box{0, 0, 800, 480}, tiles); }
}  // namespace

TEST(DeskLayoutTest, MatchesTheApprovedMockupAt800x480) {
  const auto l = desk();
  EXPECT_EQ(l.divider.x, 20);
  EXPECT_EQ(l.divider.y, 146);
  EXPECT_EQ(l.divider.w, 760);
  EXPECT_EQ(l.bookCard.x, 20);
  EXPECT_EQ(l.bookCard.y, 160);
  EXPECT_EQ(l.bookCard.w, 360);
  EXPECT_EQ(l.bookCard.h, 132);
  EXPECT_EQ(l.bookCover.x, 36);
  EXPECT_EQ(l.bookCover.y, 174);
  EXPECT_EQ(l.bookCover.w, 66);
  EXPECT_EQ(l.bookCover.h, 104);
  EXPECT_EQ(l.pomodoroCard.x, 392);
  EXPECT_EQ(l.pomodoroCard.y, 160);
  EXPECT_EQ(l.pomodoroCard.w, 388);
  EXPECT_EQ(l.pomodoroCard.h, 132);
  EXPECT_EQ(l.pomodoroButton.x, 656);
  EXPECT_EQ(l.pomodoroButton.y, 184);
  EXPECT_EQ(l.pomodoroButton.w, 112);
  EXPECT_EQ(l.pomodoroButton.h, 64);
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

TEST(DeskLayoutTest, TouchTargetsMapToTheModelActions) {
  Inputs in;
  in.book.present = true;
  in.requestedMode = DeviceModeKind::Desk;
  const auto m = buildDesk(in);
  const auto l = desk(m.tileCount);
  EXPECT_EQ(hitTest(m, l, 200, 230), Action::OpenBook);
  EXPECT_EQ(hitTest(m, l, 700, 216), Action::PomodoroPrimary);
  EXPECT_EQ(hitTest(m, l, 500, 230), Action::PomodoroOpen);
  const Action expected[5] = {Action::Library, Action::Files, Action::Transfer, Action::Settings, Action::ToggleMode};
  for (int i = 0; i < m.tileCount; ++i) {
    const Box& t = l.tiles[i];
    EXPECT_EQ(hitTest(m, l, t.x + t.w / 2, t.y + t.h / 2), expected[i]) << i;
  }
}

TEST(DeskLayoutTest, NoBookCardTapChoosesABook) {
  const auto m = buildDesk(Inputs{});
  EXPECT_EQ(hitTest(m, desk(m.tileCount), 200, 230), Action::ChooseBook);
}

TEST(DeskLayoutTest, PomodoroButtonTouchBoxIsSlightlyLargerButStaysInsideTheCard) {
  const auto m = buildDesk(Inputs{});
  const auto l = desk(m.tileCount);
  EXPECT_EQ(hitTest(m, l, l.pomodoroButton.x - 4, l.pomodoroButton.y + 10), Action::PomodoroPrimary);
  EXPECT_EQ(hitTest(m, l, l.pomodoroButton.x - 20, l.pomodoroButton.y + 10), Action::PomodoroOpen);
}

TEST(DeskLayoutTest, GapsTopBandAndTheSixthCellHitNothing) {
  const auto m = buildDesk(Inputs{});
  const auto l = desk(m.tileCount);
  EXPECT_EQ(hitTest(m, l, 100, 80), Action::None);   // the clock
  EXPECT_EQ(hitTest(m, l, 386, 230), Action::None);  // gap between the cards
  EXPECT_EQ(hitTest(m, l, 168, 380), Action::None);  // gap between tiles
  EXPECT_EQ(hitTest(m, l, 400, 470), Action::None);  // below the tiles
}
