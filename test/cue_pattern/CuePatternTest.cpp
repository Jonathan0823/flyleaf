#include <gtest/gtest.h>

#include "CuePattern.h"

using cue::Cue;

TEST(CuePattern, WorkEndedIsARisingChirp) {
  EXPECT_EQ(cue::freqAt(Cue::WorkEnded, 1, 0), 2000u);
  EXPECT_EQ(cue::freqAt(Cue::WorkEnded, 1, 149), 2000u);
  EXPECT_EQ(cue::freqAt(Cue::WorkEnded, 1, 150), 0u);  // gap
  EXPECT_EQ(cue::freqAt(Cue::WorkEnded, 1, 200), 2500u);
  EXPECT_EQ(cue::freqAt(Cue::WorkEnded, 1, 400), 3000u);
  EXPECT_EQ(cue::freqAt(Cue::WorkEnded, 1, 549), 3000u);
  EXPECT_EQ(cue::motifMs(Cue::WorkEnded), 550u);
}

TEST(CuePattern, BreakEndedIsTwoLowTones) {
  EXPECT_EQ(cue::freqAt(Cue::BreakEnded, 1, 0), 1800u);
  EXPECT_EQ(cue::freqAt(Cue::BreakEnded, 1, 299), 1800u);
  EXPECT_EQ(cue::freqAt(Cue::BreakEnded, 1, 300), 0u);
  EXPECT_EQ(cue::freqAt(Cue::BreakEnded, 1, 450), 1800u);
  EXPECT_EQ(cue::motifMs(Cue::BreakEnded), 750u);
}

TEST(CuePattern, OneRepeatFinishesAfterTheMotif) {
  EXPECT_FALSE(cue::finished(Cue::WorkEnded, 1, 549));
  EXPECT_TRUE(cue::finished(Cue::WorkEnded, 1, 550));
  EXPECT_EQ(cue::freqAt(Cue::WorkEnded, 1, 550), 0u);
}

TEST(CuePattern, RepeatsArePausedAndThenReplayTheMotif) {
  const uint32_t motif = cue::motifMs(Cue::WorkEnded);
  EXPECT_EQ(cue::freqAt(Cue::WorkEnded, 3, motif), 0u);  // pause between repeats
  EXPECT_EQ(cue::freqAt(Cue::WorkEnded, 3, motif + cue::kRepeatGapMs - 1), 0u);
  EXPECT_EQ(cue::freqAt(Cue::WorkEnded, 3, motif + cue::kRepeatGapMs), 2000u);              // second repeat
  EXPECT_EQ(cue::freqAt(Cue::WorkEnded, 3, 2 * (motif + cue::kRepeatGapMs) + 400), 3000u);  // third
  EXPECT_EQ(cue::totalMs(Cue::WorkEnded, 3), 3 * motif + 2 * cue::kRepeatGapMs);
  EXPECT_FALSE(cue::finished(Cue::WorkEnded, 3, cue::totalMs(Cue::WorkEnded, 3) - 1));
  EXPECT_TRUE(cue::finished(Cue::WorkEnded, 3, cue::totalMs(Cue::WorkEnded, 3)));
}

TEST(CuePattern, ZeroRepeatsIsSilent) {
  EXPECT_EQ(cue::totalMs(Cue::WorkEnded, 0), 0u);
  EXPECT_TRUE(cue::finished(Cue::WorkEnded, 0, 0));
  EXPECT_EQ(cue::freqAt(Cue::WorkEnded, 0, 0), 0u);
}

TEST(CuePattern, RepeatsAreCappedSoACueAlwaysEnds) {
  EXPECT_EQ(cue::totalMs(Cue::BreakEnded, 255), cue::totalMs(Cue::BreakEnded, cue::kMaxRepeats));
  EXPECT_LE(cue::totalMs(Cue::BreakEnded, cue::kMaxRepeats), 15000u);
  EXPECT_LE(cue::totalMs(Cue::WorkEnded, cue::kMaxRepeats), 15000u);
}

TEST(CuePattern, CuesAreDistinguishable) {
  EXPECT_NE(cue::freqAt(Cue::WorkEnded, 1, 0), cue::freqAt(Cue::BreakEnded, 1, 0));
  EXPECT_NE(cue::motifMs(Cue::WorkEnded), cue::motifMs(Cue::BreakEnded));
}
