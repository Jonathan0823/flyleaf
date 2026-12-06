#include <gtest/gtest.h>

#include <algorithm>
#include <cstdint>

#include "PomodoroSettings.h"

namespace {

TEST(PomodoroSettings, DefaultsMatchTheSpec) {
  const PomodoroSettings s;
  EXPECT_EQ(s.workMinutes, 25);
  EXPECT_EQ(s.breakMinutes, 5);
  EXPECT_TRUE(s.soundOn);
  EXPECT_EQ(s.soundRepeats, 3);
}

TEST(PomodoroSettings, SoundRepeatsClampToOneThroughTen) {
  EXPECT_EQ(PomodoroSettings::clampSoundRepeats(0), 1);
  EXPECT_EQ(PomodoroSettings::clampSoundRepeats(1), 1);
  EXPECT_EQ(PomodoroSettings::clampSoundRepeats(10), 10);
  EXPECT_EQ(PomodoroSettings::clampSoundRepeats(11), 10);
  EXPECT_EQ(PomodoroSettings::clampSoundRepeats(100000), 10);
}

TEST(PomodoroSettings, WorkMinutesClampToOneThroughOneTwenty) {
  EXPECT_EQ(PomodoroSettings::clampWork(0), 1);
  EXPECT_EQ(PomodoroSettings::clampWork(1), 1);
  EXPECT_EQ(PomodoroSettings::clampWork(120), 120);
  EXPECT_EQ(PomodoroSettings::clampWork(121), 120);
  EXPECT_EQ(PomodoroSettings::clampWork(100000), 120);
}

TEST(PomodoroSettings, BreakMinutesClampToOneThroughSixty) {
  EXPECT_EQ(PomodoroSettings::clampBreak(0), 1);
  EXPECT_EQ(PomodoroSettings::clampBreak(1), 1);
  EXPECT_EQ(PomodoroSettings::clampBreak(60), 60);
  EXPECT_EQ(PomodoroSettings::clampBreak(61), 60);
  EXPECT_EQ(PomodoroSettings::clampBreak(100000), 60);
}

TEST(PomodoroSettings, RoundTripsThroughTheRecord) {
  PomodoroSettings s;
  s.workMinutes = 50;
  s.breakMinutes = 10;
  s.soundOn = false;
  s.soundRepeats = 7;
  uint8_t record[PomodoroSettings::kRecordSize];
  s.serialise(record);

  PomodoroSettings loaded;
  ASSERT_TRUE(PomodoroSettings::restore(record, sizeof(record), loaded));
  EXPECT_EQ(loaded.workMinutes, 50);
  EXPECT_EQ(loaded.breakMinutes, 10);
  EXPECT_FALSE(loaded.soundOn);
  EXPECT_EQ(loaded.soundRepeats, 7);
}

// A record from before the repeat count existed has 0 in byte 6 under a valid checksum.
TEST(PomodoroSettings, OldRecordWithoutRepeatsGetsTheDefault) {
  PomodoroSettings s;
  s.soundRepeats = 0;  // what serialise writes for a pre-repeat record
  uint8_t record[PomodoroSettings::kRecordSize];
  s.serialise(record);
  ASSERT_EQ(record[6], 0);

  PomodoroSettings loaded;
  ASSERT_TRUE(PomodoroSettings::restore(record, sizeof(record), loaded));
  EXPECT_TRUE(loaded.soundOn);
  EXPECT_EQ(loaded.soundRepeats, PomodoroSettings::kDefaultSoundRepeats);
}

TEST(PomodoroSettings, RejectsBadRecordsAndFallsBackToDefaults) {
  PomodoroSettings s;
  s.workMinutes = 50;
  uint8_t record[PomodoroSettings::kRecordSize];
  s.serialise(record);

  PomodoroSettings loaded;
  loaded.workMinutes = 90;
  EXPECT_FALSE(PomodoroSettings::restore(nullptr, 0, loaded));
  EXPECT_EQ(loaded.workMinutes, 25);

  EXPECT_FALSE(PomodoroSettings::restore(record, sizeof(record) - 1, loaded));

  uint8_t corrupt[PomodoroSettings::kRecordSize];
  std::copy(record, record + sizeof(record), corrupt);
  corrupt[2] ^= 0x01;
  EXPECT_FALSE(PomodoroSettings::restore(corrupt, sizeof(corrupt), loaded));

  std::copy(record, record + sizeof(record), corrupt);
  corrupt[0] = 99;
  EXPECT_FALSE(PomodoroSettings::restore(corrupt, sizeof(corrupt), loaded));
  EXPECT_EQ(loaded.workMinutes, 25);
}

TEST(PomodoroSettings, ClampsOutOfRangeValuesOnRestore) {
  PomodoroSettings s;
  s.workMinutes = 9999;  // bypasses the setters on purpose
  s.breakMinutes = 0;
  s.soundRepeats = 200;
  uint8_t record[PomodoroSettings::kRecordSize];
  s.serialise(record);

  PomodoroSettings loaded;
  ASSERT_TRUE(PomodoroSettings::restore(record, sizeof(record), loaded));
  EXPECT_EQ(loaded.workMinutes, 120);
  EXPECT_EQ(loaded.breakMinutes, 1);
  EXPECT_EQ(loaded.soundRepeats, 10);
}

}  // namespace
