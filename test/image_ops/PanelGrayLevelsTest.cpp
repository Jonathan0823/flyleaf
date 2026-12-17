#include <gtest/gtest.h>

#include "BitmapHelpers.h"

TEST(PanelGrayLevels, EvenLevelsKeepBalancedThresholds) {
  const uint8_t even[4] = {0, 85, 170, 255};
  setPanelGrayLevels(even);
  int value = -1;
  EXPECT_EQ(quantizePanelLevel(42, value), 0);
  EXPECT_EQ(quantizePanelLevel(43, value), 1);
  EXPECT_EQ(value, 85);
  EXPECT_EQ(quantizePanelLevel(127, value), 1);
  EXPECT_EQ(quantizePanelLevel(128, value), 2);
  EXPECT_EQ(quantizePanelLevel(212, value), 2);
  EXPECT_EQ(quantizePanelLevel(213, value), 3);
  EXPECT_STREQ(panelGrayLevelsTag(), "");
}

TEST(PanelGrayLevels, MeasuredLevelsMoveThresholdsAndCacheNames) {
  const uint8_t tuned[4] = {0, 87, 168, 255};
  setPanelGrayLevels(tuned);
  int value = -1;
  EXPECT_EQ(quantizePanelLevel(90, value), 1);
  EXPECT_EQ(value, 87);
  EXPECT_EQ(quantizePanelLevel(43, value), 0);
  EXPECT_EQ(quantizePanelLevel(44, value), 1);
  EXPECT_EQ(quantizePanelLevel(211, value), 2);
  EXPECT_EQ(quantizePanelLevel(212, value), 3);
  EXPECT_STREQ(panelGrayLevelsTag(), "_lv0057a8ff");
  const uint8_t even[4] = {0, 85, 170, 255};
  setPanelGrayLevels(even);
}
