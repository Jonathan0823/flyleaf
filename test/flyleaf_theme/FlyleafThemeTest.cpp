#include <gtest/gtest.h>

#include "src/components/themes/flyleaf/FlyleafHeader.h"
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

TEST(FlyleafDeskMetrics, SlimSingleRowHeader) {
  const ThemeMetrics& d = FlyleafMetrics::deskValues;
  EXPECT_EQ(d.headerHeight, 56);
  EXPECT_EQ(d.headerUnderlineSize, 2);
  EXPECT_TRUE(d.headerTitleBold);
  EXPECT_TRUE(d.headerClockCentered);
  EXPECT_EQ(d.headerSidePadding, FlyleafMetrics::values.headerSidePadding);
}

TEST(FlyleafDeskMetrics, HandheldKeepsLyraHeader) {
  EXPECT_FALSE(FlyleafMetrics::values.headerTitleBold);
  EXPECT_EQ(FlyleafMetrics::values.headerHeight, 84);
  EXPECT_FALSE(LyraMetrics::values.headerTitleBold);
}

TEST(FlyleafDeskMetrics, OnlyHeaderDiffersFromHandheld) {
  const ThemeMetrics& d = FlyleafMetrics::deskValues;
  const ThemeMetrics& h = FlyleafMetrics::values;
  EXPECT_EQ(d.listInset, h.listInset);
  EXPECT_EQ(d.listRowRadius, h.listRowRadius);
  EXPECT_EQ(d.controlRadius, h.controlRadius);
  EXPECT_EQ(d.topPadding, h.topPadding);
}

TEST(FlyleafSlimHeader, BatteryReserveCountsGlyphAndLabel) {
  EXPECT_EQ(FlyleafHeader::batteryReserve(16, -1, 4), 18);
  EXPECT_EQ(FlyleafHeader::batteryReserve(16, 30, 4), 52);
}

TEST(FlyleafSlimHeader, TitleStopsBeforeCentredClock) {
  // Band 800 wide, clock 60 wide: clock spans 370..430, title may reach 362.
  EXPECT_EQ(FlyleafHeader::titleLimitRight(0, 800, 60), 362);
  EXPECT_EQ(FlyleafHeader::titleLimitRight(10, 792, 60), 10 + 366 - 8);
}

TEST(FlyleafSlimHeader, LabelZoneSitsBetweenClockAndBattery) {
  const auto z = FlyleafHeader::labelZone(0, 800, 22, 52, 60);
  EXPECT_EQ(z.left, 438);   // clock ends at 430, +8
  EXPECT_EQ(z.right, 718);  // 800 - 22 - 52 - 8
  EXPECT_EQ(z.width, 280);
}

TEST(FlyleafSlimHeader, LabelZoneNeverNegative) {
  const auto z = FlyleafHeader::labelZone(0, 300, 22, 200, 120);
  EXPECT_EQ(z.width, 0);
}

TEST(FlyleafMetrics, ButtonHintSizesMatchLyra) {
  EXPECT_EQ(FlyleafMetrics::values.buttonHintsHeight, LyraMetrics::values.buttonHintsHeight);
  EXPECT_EQ(FlyleafMetrics::values.sideButtonHintsWidth, LyraMetrics::values.sideButtonHintsWidth);
}
