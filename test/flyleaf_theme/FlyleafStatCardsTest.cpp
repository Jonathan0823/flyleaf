#include <gtest/gtest.h>

#include <cstring>

#include "src/components/FlyleafStatCards.h"

using flyleafcards::column;
using flyleafcards::splitLabelValue;

TEST(FlyleafStatCards, TwoColumnsFillTheRowWithAGap) {
  const auto a = column(24, 432, 12, 2, 0);
  const auto b = column(24, 432, 12, 2, 1);
  EXPECT_EQ(a.x, 24);
  EXPECT_EQ(a.w, 210);
  EXPECT_EQ(b.x, 246);
  EXPECT_EQ(b.x + b.w, 24 + 432);
}

TEST(FlyleafStatCards, LastColumnTakesTheRemainder) {
  const auto last = column(0, 101, 1, 2, 1);
  EXPECT_EQ(last.x + last.w, 101);
  EXPECT_EQ(column(0, 101, 1, 2, 0).w, 50);
}

TEST(FlyleafStatCards, DegenerateInputsReturnTheWholeRow) {
  EXPECT_EQ(column(10, 100, 4, 1, 0).w, 100);
  EXPECT_EQ(column(10, 100, 4, 0, 0).w, 100);
  EXPECT_EQ(column(10, 100, 4, 2, 5).x, 10);
}

TEST(FlyleafStatCards, SplitsLabelAndValueAtTheColon) {
  char label[32];
  const char* value = splitLabelValue("Current streak: 12", label, sizeof(label));
  EXPECT_STREQ(label, "Current streak");
  EXPECT_STREQ(value, "12");
}

TEST(FlyleafStatCards, NoColonMeansWholeTextIsTheValue) {
  char label[8] = "xx";
  const char* value = splitLabelValue("12 days", label, sizeof(label));
  EXPECT_STREQ(label, "");
  EXPECT_STREQ(value, "12 days");
}

TEST(FlyleafStatCards, LongLabelIsCutToTheBuffer) {
  char label[5];
  const char* value = splitLabelValue("Best streak: 3", label, sizeof(label));
  EXPECT_STREQ(label, "Best");
  EXPECT_STREQ(value, "3");
}
