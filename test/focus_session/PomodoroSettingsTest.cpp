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
  uint8_t record[PomodoroSettings::kRecordSize];
  s.serialise(record);

  PomodoroSettings loaded;
  ASSERT_TRUE(PomodoroSettings::restore(record, sizeof(record), loaded));
  EXPECT_EQ(loaded.workMinutes, 50);
  EXPECT_EQ(loaded.breakMinutes, 10);
  EXPECT_FALSE(loaded.soundOn);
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
  uint8_t record[PomodoroSettings::kRecordSize];
  s.serialise(record);

  PomodoroSettings loaded;
  ASSERT_TRUE(PomodoroSettings::restore(record, sizeof(record), loaded));
  EXPECT_EQ(loaded.workMinutes, 120);
  EXPECT_EQ(loaded.breakMinutes, 1);
}

}  // namespace
