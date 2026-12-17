#include <gtest/gtest.h>

#include "home/CoverGridRedraw.h"

using namespace homemodel;

TEST(CoverGridRedrawTest, CachedCoverIsNoChange) {
  EXPECT_FALSE(gridCoverChanged(true, true, false));
}

TEST(CoverGridRedrawTest, CoverlessBookStaysQuiet) { EXPECT_FALSE(gridCoverChanged(false, false, false)); }

TEST(CoverGridRedrawTest, PathFoundOnDiskIsAChange) { EXPECT_TRUE(gridCoverChanged(false, true, false)); }

TEST(CoverGridRedrawTest, FailureClearingThePathIsAChange) { EXPECT_TRUE(gridCoverChanged(true, false, false)); }

TEST(CoverGridRedrawTest, GeneratedCoverIsAChangeEvenWithTheSamePath) {
  EXPECT_TRUE(gridCoverChanged(true, true, true));
}
