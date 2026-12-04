#include <gtest/gtest.h>

#include "CuePattern.h"

using cue::Cue;

TEST(CuePattern, WorkEndedIsTwoShortBeeps) {
  EXPECT_EQ(cue::freqAt(Cue::WorkEnded, 0), 2000u);
  EXPECT_EQ(cue::freqAt(Cue::WorkEnded, 119), 2000u);
  EXPECT_EQ(cue::freqAt(Cue::WorkEnded, 120), 0u);  // gap
  EXPECT_EQ(cue::freqAt(Cue::WorkEnded, 219), 0u);
  EXPECT_EQ(cue::freqAt(Cue::WorkEnded, 220), 2000u);  // second beep
  EXPECT_EQ(cue::freqAt(Cue::WorkEnded, 339), 2000u);
}

TEST(CuePattern, WorkEndedFinishesAfterSecondBeep) {
  EXPECT_FALSE(cue::finished(Cue::WorkEnded, 339));
  EXPECT_TRUE(cue::finished(Cue::WorkEnded, 340));
  EXPECT_EQ(cue::freqAt(Cue::WorkEnded, 340), 0u);
}

TEST(CuePattern, BreakEndedIsOneLongerBeep) {
  EXPECT_EQ(cue::freqAt(Cue::BreakEnded, 0), 1500u);
  EXPECT_EQ(cue::freqAt(Cue::BreakEnded, 499), 1500u);
  EXPECT_FALSE(cue::finished(Cue::BreakEnded, 499));
  EXPECT_TRUE(cue::finished(Cue::BreakEnded, 500));
  EXPECT_EQ(cue::freqAt(Cue::BreakEnded, 500), 0u);
}

TEST(CuePattern, CuesAreDistinguishable) {
  EXPECT_NE(cue::freqAt(Cue::WorkEnded, 0), cue::freqAt(Cue::BreakEnded, 0));
  EXPECT_GT(cue::totalMs(Cue::BreakEnded), cue::kWorkEnded[0].durationMs);
}
