#include <gtest/gtest.h>

#include <cstring>

#include "src/components/FlyleafCards.h"
#include "src/components/FlyleafStyle.h"

using flyleafcards::column;
using flyleafcards::splitLabelValue;

TEST(FlyleafCards, TwoColumnsFillTheRowWithAGap) {
  const auto a = column(24, 432, 12, 2, 0);
  const auto b = column(24, 432, 12, 2, 1);
  EXPECT_EQ(a.x, 24);
  EXPECT_EQ(a.w, 210);
  EXPECT_EQ(b.x, 246);
  EXPECT_EQ(b.x + b.w, 24 + 432);
}

TEST(FlyleafCards, LastColumnTakesTheRemainder) {
  const auto last = column(0, 101, 1, 2, 1);
  EXPECT_EQ(last.x + last.w, 101);
  EXPECT_EQ(column(0, 101, 1, 2, 0).w, 50);
}

TEST(FlyleafCards, DegenerateInputsReturnTheWholeRow) {
  EXPECT_EQ(column(10, 100, 4, 1, 0).w, 100);
  EXPECT_EQ(column(10, 100, 4, 0, 0).w, 100);
  EXPECT_EQ(column(10, 100, 4, 2, 5).x, 10);
}

TEST(FlyleafCards, SplitsLabelAndValueAtTheColon) {
  char label[32];
  const char* value = splitLabelValue("Current streak: 12", label, sizeof(label));
  EXPECT_STREQ(label, "Current streak");
  EXPECT_STREQ(value, "12");
}

TEST(FlyleafCards, NoColonMeansWholeTextIsTheValue) {
  char label[8] = "xx";
  const char* value = splitLabelValue("12 days", label, sizeof(label));
  EXPECT_STREQ(label, "");
  EXPECT_STREQ(value, "12 days");
}

TEST(FlyleafCards, LongLabelIsCutToTheBuffer) {
  char label[5];
  const char* value = splitLabelValue("Best streak: 3", label, sizeof(label));
  EXPECT_STREQ(label, "Best");
  EXPECT_STREQ(value, "3");
}

TEST(FlyleafCards, HandheldGridIsOneColumn) {
  const auto g = flyleafcards::grid(480 - 48, 12);
  EXPECT_EQ(g.columns, 1);
  EXPECT_EQ(g.cardW, 432);
}

TEST(FlyleafCards, DeskGridIsTwoColumnsFillingTheWidth) {
  const auto g = flyleafcards::grid(800 - 80, 12);
  EXPECT_EQ(g.columns, 2);
  EXPECT_EQ(flyleafcards::cardX(g, 40, 1) + g.cardW, 40 + 720);
  EXPECT_EQ(flyleafcards::cardX(g, 40, 0), 40);
}

TEST(FlyleafCards, CardsHeightCountsRows) {
  const auto one = flyleafcards::grid(432, 10);
  const auto two = flyleafcards::grid(720, 10);
  EXPECT_EQ(flyleafcards::cardsHeight(one, 2, 50), 110);
  EXPECT_EQ(flyleafcards::cardsHeight(two, 2, 50), 50);
  EXPECT_EQ(flyleafcards::cardsHeight(two, 0, 50), 0);
}

TEST(FlyleafStyleText, CapitalsOnlyTouchAscii) {
  char out[8];
  flyleafstyle::asciiCapitals("This week", out, sizeof(out));
  EXPECT_STREQ(out, "THIS WE");  // 7 chars + terminator
  flyleafstyle::asciiCapitals("\xC3\xA9t\xC3\xA9", out, sizeof(out));
  EXPECT_STREQ(out, "\xC3\xA9T\xC3\xA9");
}
