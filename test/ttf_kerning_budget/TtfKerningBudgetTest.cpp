#include <gtest/gtest.h>

#include "TtfKerningBudget.h"

TEST(TtfKerningBudget, PsramBoardsGetAbout256KbForGpos) {
  EXPECT_EQ(ttfkerning::gposBudgetBytes(true), 262144u);
}

TEST(TtfKerningBudget, BoardsWithoutPsramSkipGpos) {
  EXPECT_EQ(ttfkerning::gposBudgetBytes(false), 0u);
}
