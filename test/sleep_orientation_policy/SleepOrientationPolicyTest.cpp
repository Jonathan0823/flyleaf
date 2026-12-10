#include <gtest/gtest.h>

#include "SleepOrientationPolicy.h"

using sleeporientation::AutoRotate;
using sleeporientation::decideFacing;
using sleeporientation::Facing;
using sleeporientation::facingAfterCheck;
using sleeporientation::facingForSleep;
using sleeporientation::keepsLastFacing;

TEST(SleepOrientationPolicy, ClearReadingsPickTheFacing) {
  EXPECT_EQ(decideFacing(0.98f, Facing::UpsideDown), Facing::Upright);
  EXPECT_EQ(decideFacing(-0.98f, Facing::Upright), Facing::UpsideDown);
  EXPECT_EQ(decideFacing(0.5f, Facing::UpsideDown), Facing::Upright);
  EXPECT_EQ(decideFacing(-0.5f, Facing::Upright), Facing::UpsideDown);
}

TEST(SleepOrientationPolicy, NearLevelKeepsTheCurrentFacing) {
  for (const float g : {0.0f, 0.2f, -0.2f, 0.49f, -0.49f}) {
    EXPECT_EQ(decideFacing(g, Facing::Upright), Facing::Upright) << g;
    EXPECT_EQ(decideFacing(g, Facing::UpsideDown), Facing::UpsideDown) << g;
  }
}

TEST(SleepOrientationPolicy, OffAlwaysUsesTheDefault) {
  EXPECT_EQ(facingForSleep(AutoRotate::Off, Facing::UpsideDown, false, Facing::Upright, true, 1.0f),
            Facing::UpsideDown);
  EXPECT_EQ(facingForSleep(AutoRotate::Off, Facing::Upright, false, Facing::Upright, true, -1.0f), Facing::Upright);
}

TEST(SleepOrientationPolicy, AutomaticFollowsAClearReadingAtSleep) {
  EXPECT_EQ(facingForSleep(AutoRotate::Automatic, Facing::Upright, false, Facing::Upright, true, -0.9f),
            Facing::UpsideDown);
  EXPECT_EQ(facingForSleep(AutoRotate::Automatic, Facing::UpsideDown, false, Facing::Upright, true, 0.9f),
            Facing::Upright);
}

TEST(SleepOrientationPolicy, AutomaticFallsBackToTheDefaultAtSleep) {
  // Flat on a desk, or no IMU reading, with nothing remembered.
  EXPECT_EQ(facingForSleep(AutoRotate::Automatic, Facing::UpsideDown, false, Facing::Upright, true, 0.1f),
            Facing::UpsideDown);
  EXPECT_EQ(facingForSleep(AutoRotate::Automatic, Facing::UpsideDown, false, Facing::Upright, false, 1.0f),
            Facing::UpsideDown);
}

TEST(SleepOrientationPolicy, OnButtonStartsFromTheDefaultWhateverTheReading) {
  EXPECT_EQ(facingForSleep(AutoRotate::OnButton, Facing::Upright, false, Facing::Upright, true, -0.9f),
            Facing::Upright);
  EXPECT_EQ(facingForSleep(AutoRotate::OnButton, Facing::UpsideDown, false, Facing::Upright, true, 0.9f),
            Facing::UpsideDown);
}

TEST(SleepOrientationPolicy, OnButtonStartsFromTheLastFacing) {
  EXPECT_EQ(facingForSleep(AutoRotate::OnButton, Facing::Upright, true, Facing::UpsideDown, false, 0.0f),
            Facing::UpsideDown);
  EXPECT_EQ(facingForSleep(AutoRotate::OnButton, Facing::UpsideDown, true, Facing::Upright, true, -0.9f),
            Facing::Upright);
}

TEST(SleepOrientationPolicy, OnButtonFallsBackToTheDefaultWithoutALastFacing) {
  EXPECT_EQ(facingForSleep(AutoRotate::OnButton, Facing::UpsideDown, false, Facing::Upright, false, 0.0f),
            Facing::UpsideDown);
}

TEST(SleepOrientationPolicy, OffIgnoresTheLastFacing) {
  EXPECT_EQ(facingForSleep(AutoRotate::Off, Facing::Upright, true, Facing::UpsideDown, false, 0.0f), Facing::Upright);
}

TEST(SleepOrientationPolicy, AutomaticUsesTheLastFacingWhenTheReadingIsUnclear) {
  // Near level.
  EXPECT_EQ(facingForSleep(AutoRotate::Automatic, Facing::Upright, true, Facing::UpsideDown, true, 0.1f),
            Facing::UpsideDown);
  // No reading, or a failed one.
  EXPECT_EQ(facingForSleep(AutoRotate::Automatic, Facing::Upright, true, Facing::UpsideDown, false, 0.0f),
            Facing::UpsideDown);
  EXPECT_EQ(facingForSleep(AutoRotate::Automatic, Facing::UpsideDown, true, Facing::Upright, false, 0.0f),
            Facing::Upright);
}

TEST(SleepOrientationPolicy, AutomaticClearReadingBeatsTheLastFacing) {
  EXPECT_EQ(facingForSleep(AutoRotate::Automatic, Facing::Upright, true, Facing::Upright, true, -0.9f),
            Facing::UpsideDown);
  EXPECT_EQ(facingForSleep(AutoRotate::Automatic, Facing::UpsideDown, true, Facing::UpsideDown, true, 0.9f),
            Facing::Upright);
}

TEST(SleepOrientationPolicy, LastFacingSurvivesWhileDefaultAndModeMatch) {
  EXPECT_TRUE(keepsLastFacing(Facing::Upright, AutoRotate::OnButton, Facing::Upright, AutoRotate::OnButton));
}

TEST(SleepOrientationPolicy, ChangedDefaultOrModeForgetsTheLastFacing) {
  EXPECT_FALSE(keepsLastFacing(Facing::Upright, AutoRotate::OnButton, Facing::UpsideDown, AutoRotate::OnButton));
  EXPECT_FALSE(keepsLastFacing(Facing::Upright, AutoRotate::OnButton, Facing::Upright, AutoRotate::Automatic));
  EXPECT_FALSE(keepsLastFacing(Facing::Upright, AutoRotate::Off, Facing::Upright, AutoRotate::OnButton));
}

TEST(SleepOrientationPolicy, OnButtonPressTurnsTheScreenOver) {
  EXPECT_EQ(facingAfterCheck(AutoRotate::OnButton, Facing::Upright, false, 0.0f), Facing::UpsideDown);
  EXPECT_EQ(facingAfterCheck(AutoRotate::OnButton, Facing::UpsideDown, false, 0.0f), Facing::Upright);
  // The IMU is not consulted.
  EXPECT_EQ(facingAfterCheck(AutoRotate::OnButton, Facing::Upright, true, 0.9f), Facing::UpsideDown);
}

TEST(SleepOrientationPolicy, AutomaticCheckFollowsTheImu) {
  EXPECT_EQ(facingAfterCheck(AutoRotate::Automatic, Facing::Upright, true, -0.9f), Facing::UpsideDown);
  EXPECT_EQ(facingAfterCheck(AutoRotate::Automatic, Facing::Upright, true, 0.9f), Facing::Upright);
  EXPECT_EQ(facingAfterCheck(AutoRotate::Automatic, Facing::UpsideDown, true, 0.1f), Facing::UpsideDown);
  EXPECT_EQ(facingAfterCheck(AutoRotate::Automatic, Facing::UpsideDown, false, 0.9f), Facing::UpsideDown);
}

TEST(SleepOrientationPolicy, UnknownSettingValuesMeanOff) {
  EXPECT_EQ(sleeporientation::autoRotateFromSetting(0), AutoRotate::Off);
  EXPECT_EQ(sleeporientation::autoRotateFromSetting(1), AutoRotate::OnButton);
  EXPECT_EQ(sleeporientation::autoRotateFromSetting(2), AutoRotate::Automatic);
  EXPECT_EQ(sleeporientation::autoRotateFromSetting(7), AutoRotate::Off);
}

TEST(SleepOrientationPolicy, DefaultFacingSetting) {
  using sleeporientation::preferredFacing;
  EXPECT_EQ(preferredFacing(0, true), Facing::Upright);
  EXPECT_EQ(preferredFacing(1, false), Facing::UpsideDown);
  EXPECT_EQ(preferredFacing(2, true), Facing::UpsideDown);
  EXPECT_EQ(preferredFacing(2, false), Facing::Upright);
  EXPECT_EQ(preferredFacing(9, true), Facing::Upright);
}
