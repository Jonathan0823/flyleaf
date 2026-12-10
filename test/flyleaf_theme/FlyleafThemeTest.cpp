#include <gtest/gtest.h>

#include "src/components/themes/flyleaf/FlyleafTheme.h"

TEST(FlyleafMetrics, UsesFlyleafShape) {
  const ThemeMetrics& m = FlyleafMetrics::values;
  EXPECT_EQ(m.contentSidePadding, 24);
  EXPECT_EQ(m.listInset, 24);
  EXPECT_EQ(m.listSelectionStyle, 0);
  EXPECT_EQ(m.listRowRadius, 10);
  EXPECT_EQ(m.controlRadius, 10);
  EXPECT_EQ(m.sheetRadius, 12);
  EXPECT_EQ(m.capsuleRadius, 12);
  EXPECT_EQ(m.popupCornerRadius, 12);
  EXPECT_EQ(m.popupFrameThickness, 2);
}

TEST(FlyleafMetrics, HeaderMatchesLyra) {
  const ThemeMetrics& f = FlyleafMetrics::values;
  const ThemeMetrics& l = LyraMetrics::values;
  EXPECT_EQ(f.headerHeight, l.headerHeight);
  EXPECT_EQ(f.headerSidePadding, l.headerSidePadding);
  EXPECT_EQ(f.headerUnderlineSize, l.headerUnderlineSize);
  EXPECT_EQ(f.headerTitleAlign, l.headerTitleAlign);
  EXPECT_EQ(f.topPadding, l.topPadding);
  EXPECT_EQ(f.batteryBarHeight, l.batteryBarHeight);
}

TEST(FlyleafMetrics, ButtonHintSizesMatchLyra) {
  EXPECT_EQ(FlyleafMetrics::values.buttonHintsHeight, LyraMetrics::values.buttonHintsHeight);
  EXPECT_EQ(FlyleafMetrics::values.sideButtonHintsWidth, LyraMetrics::values.sideButtonHintsWidth);
}
