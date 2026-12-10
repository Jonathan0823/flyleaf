#include <gtest/gtest.h>

#include "src/activities/stats/StatsLayout.h"

TEST(StatsLayout, HandheldIsOneColumn) {
  const auto g = statslayout::grid(480 - 48, 12);
  EXPECT_EQ(g.columns, 1);
  EXPECT_EQ(g.cardW, 432);
}

TEST(StatsLayout, DeskIsTwoColumnsFillingTheWidth) {
  const auto g = statslayout::grid(800 - 80, 12);
  EXPECT_EQ(g.columns, 2);
  EXPECT_EQ(statslayout::cardX(g, 40, 1) + g.cardW, 40 + 720);
  EXPECT_EQ(statslayout::cardX(g, 40, 0), 40);
}

TEST(StatsLayout, CardsHeightCountsRows) {
  const auto one = statslayout::grid(432, 10);
  const auto two = statslayout::grid(720, 10);
  EXPECT_EQ(statslayout::cardsHeight(one, 2, 50), 110);
  EXPECT_EQ(statslayout::cardsHeight(two, 2, 50), 50);
  EXPECT_EQ(statslayout::cardsHeight(two, 0, 50), 0);
}

TEST(StatsLayout, BodyFitsTheShortestScreen) {
  // Desk X3 792x528 minus an 84 px header with its padding and the 40 px button hints leaves the body ~370 px.
  const auto g = statslayout::grid(792 - 80, 12);
  EXPECT_LE(statslayout::bodyHeight(g, 20, 8, 56, 20), 528 - 84 - 40 - 40);
}

TEST(StatsLayout, CapitalsOnlyTouchAscii) {
  char out[8];
  statslayout::toCapitals("This week", out, sizeof(out));
  EXPECT_STREQ(out, "THIS WE");  // 7 chars + terminator
  statslayout::toCapitals("\xC3\xA9t\xC3\xA9", out, sizeof(out));
  EXPECT_STREQ(out, "\xC3\xA9T\xC3\xA9");
}
