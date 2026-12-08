#include <gtest/gtest.h>

#include "SleepOrientationPolicy.h"

using sleeporientation::AutoRotate;
using sleeporientation::decideFacing;
using sleeporientation::Facing;
using sleeporientation::facingForSleep;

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
  EXPECT_EQ(facingForSleep(AutoRotate::Off, Facing::UpsideDown, true, 1.0f), Facing::UpsideDown);
  EXPECT_EQ(facingForSleep(AutoRotate::Off, Facing::Upright, true, -1.0f), Facing::Upright);
}

TEST(SleepOrientationPolicy, AutoModesFollowAClearReading) {
  for (const auto mode : {AutoRotate::OnButton, AutoRotate::Automatic}) {
    EXPECT_EQ(facingForSleep(mode, Facing::Upright, true, -0.9f), Facing::UpsideDown);
    EXPECT_EQ(facingForSleep(mode, Facing::UpsideDown, true, 0.9f), Facing::Upright);
  }
}

TEST(SleepOrientationPolicy, AutoModesFallBackToTheDefault) {
  // Flat on a desk, or no IMU reading.
  EXPECT_EQ(facingForSleep(AutoRotate::Automatic, Facing::UpsideDown, true, 0.1f), Facing::UpsideDown);
  EXPECT_EQ(facingForSleep(AutoRotate::OnButton, Facing::UpsideDown, false, 1.0f), Facing::UpsideDown);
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
