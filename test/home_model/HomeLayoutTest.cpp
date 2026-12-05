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
  const auto m = build(in);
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
  const auto m = build(Inputs{});
  EXPECT_EQ(hitTest(m, sticky(), 240, 280), Action::ChooseBook);
}

TEST(HomeLayoutTest, PomodoroBarOutsideTheButtonOpensThePomodoroScreen) {
  const auto m = build(Inputs{});
  EXPECT_EQ(hitTest(m, sticky(), 120, 414), Action::PomodoroOpen);
}

TEST(HomeLayoutTest, ButtonTouchBoxIsSlightlyLargerThanDrawnButNeverLeavesTheBar) {
  const auto m = build(Inputs{});
  const auto l = sticky();
  EXPECT_EQ(hitTest(m, l, l.pomodoroButton.x - 4, l.pomodoroButton.y + 10), Action::PomodoroPrimary);
  EXPECT_EQ(hitTest(m, l, l.pomodoroButton.x - 20, l.pomodoroButton.y + 10), Action::PomodoroOpen);
}

TEST(HomeLayoutTest, EmptyLibrarySlotAndGapsHitNothing) {
  const auto m = build(Inputs{});  // five tiles: the sixth cell is empty
  const auto l = sticky();
  EXPECT_EQ(hitTest(m, l, l.tiles[5].x + 10, l.tiles[5].y + 10), Action::None);
  EXPECT_EQ(hitTest(m, l, 100, 100), Action::None);  // the clock
  EXPECT_EQ(hitTest(m, l, 164, 540), Action::None);  // gap between tiles
  EXPECT_EQ(hitTest(m, l, 240, 780), Action::None);  // below the tiles
}
