#include <gtest/gtest.h>

#include <algorithm>
#include <cstdint>

#include "PomodoroSettings.h"

namespace {

TEST(PomodoroSettings, DefaultsMatchTheSpec) {
  const PomodoroSettings s;
  EXPECT_EQ(s.workMinutes(), 25);
  EXPECT_EQ(s.breakMinutes(), 5);
  EXPECT_EQ(s.selected, 0);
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
  s.selectPreset(1);
  s.setWorkMinutes(55);
  s.setBreakMinutes(11);
  s.soundOn = false;
  s.soundRepeats = 7;
  uint8_t record[PomodoroSettings::kRecordSize];
  s.serialise(record);

  PomodoroSettings loaded;
  ASSERT_TRUE(PomodoroSettings::restore(record, sizeof(record), loaded));
  EXPECT_EQ(loaded.selected, 1);
  EXPECT_EQ(loaded.workMinutes(), 55);
  EXPECT_EQ(loaded.breakMinutes(), 11);
  EXPECT_EQ(loaded.presets[0].workMinutes, 25);
  EXPECT_EQ(loaded.presets[0].breakMinutes, 5);
  EXPECT_EQ(loaded.presets[2].workMinutes, 90);
  EXPECT_EQ(loaded.presets[2].breakMinutes, 15);
  EXPECT_FALSE(loaded.soundOn);
  EXPECT_EQ(loaded.soundRepeats, 7);
}

// A record from before the repeat count existed has 0 in byte 6 under a valid checksum.
TEST(PomodoroSettings, RecordWithoutRepeatsGetsTheDefault) {
  PomodoroSettings s;
  s.soundRepeats = 0;  // a zero repeat byte under a valid checksum
  uint8_t record[PomodoroSettings::kRecordSize];
  s.serialise(record);
  ASSERT_EQ(record[3], 0);

  PomodoroSettings loaded;
  ASSERT_TRUE(PomodoroSettings::restore(record, sizeof(record), loaded));
  EXPECT_TRUE(loaded.soundOn);
  EXPECT_EQ(loaded.soundRepeats, PomodoroSettings::kDefaultSoundRepeats);
}

TEST(PomodoroSettings, RejectsBadRecordsAndFallsBackToDefaults) {
  PomodoroSettings s;
  s.setWorkMinutes(50);
  uint8_t record[PomodoroSettings::kRecordSize];
  s.serialise(record);

  PomodoroSettings loaded;
  loaded.selectPreset(2);
  EXPECT_FALSE(PomodoroSettings::restore(nullptr, 0, loaded));
  EXPECT_EQ(loaded.workMinutes(), 25);
  EXPECT_EQ(loaded.selected, 0);

  EXPECT_FALSE(PomodoroSettings::restore(record, sizeof(record) - 1, loaded));

  uint8_t corrupt[PomodoroSettings::kRecordSize];
  std::copy(record, record + sizeof(record), corrupt);
  corrupt[2] ^= 0x01;
  EXPECT_FALSE(PomodoroSettings::restore(corrupt, sizeof(corrupt), loaded));

  std::copy(record, record + sizeof(record), corrupt);
  corrupt[0] = 99;
  EXPECT_FALSE(PomodoroSettings::restore(corrupt, sizeof(corrupt), loaded));
  EXPECT_EQ(loaded.workMinutes(), 25);
}

TEST(PomodoroSettings, ClampsOutOfRangeValuesOnRestore) {
  PomodoroSettings s;
  s.presets[0].workMinutes = 9999;  // bypasses the setters on purpose
  s.presets[0].breakMinutes = 0;
  s.presets[1].workMinutes = 0;
  s.presets[2].breakMinutes = 9999;
  s.soundRepeats = 200;
  uint8_t record[PomodoroSettings::kRecordSize];
  s.serialise(record);

  PomodoroSettings loaded;
  ASSERT_TRUE(PomodoroSettings::restore(record, sizeof(record), loaded));
  EXPECT_EQ(loaded.workMinutes(), 120);
  EXPECT_EQ(loaded.breakMinutes(), 1);
  EXPECT_EQ(loaded.presets[1].workMinutes, 1);
  EXPECT_EQ(loaded.presets[2].breakMinutes, 60);
  EXPECT_EQ(loaded.soundRepeats, 10);
}

TEST(PomodoroSettings, DefaultPresetsAreTwentyFiveFiftyAndNinety) {
  const PomodoroSettings s;
  EXPECT_EQ(s.presets[0].workMinutes, 25);
  EXPECT_EQ(s.presets[0].breakMinutes, 5);
  EXPECT_EQ(s.presets[1].workMinutes, 50);
  EXPECT_EQ(s.presets[1].breakMinutes, 10);
  EXPECT_EQ(s.presets[2].workMinutes, 90);
  EXPECT_EQ(s.presets[2].breakMinutes, 15);
  EXPECT_EQ(s.selected, 0);
}

TEST(PomodoroSettings, EffectiveLengthsFollowTheSelectedPreset) {
  PomodoroSettings s;
  s.selectPreset(1);
  EXPECT_EQ(s.workMinutes(), 50);
  EXPECT_EQ(s.breakMinutes(), 10);
  s.selectPreset(2);
  EXPECT_EQ(s.workMinutes(), 90);
  EXPECT_EQ(s.breakMinutes(), 15);
}

TEST(PomodoroSettings, SelectPresetClampsAnOutOfRangeIndex) {
  PomodoroSettings s;
  s.selectPreset(3);
  EXPECT_EQ(s.selected, 2);
  s.selectPreset(100000);
  EXPECT_EQ(s.selected, 2);
  s.selectPreset(0);
  EXPECT_EQ(s.selected, 0);
}

TEST(PomodoroSettings, EditingChangesOnlyTheSelectedPreset) {
  PomodoroSettings s;
  s.selectPreset(1);
  s.setWorkMinutes(45);
  s.setBreakMinutes(8);
  EXPECT_EQ(s.presets[1].workMinutes, 45);
  EXPECT_EQ(s.presets[1].breakMinutes, 8);
  EXPECT_EQ(s.presets[0].workMinutes, 25);
  EXPECT_EQ(s.presets[0].breakMinutes, 5);
  EXPECT_EQ(s.presets[2].workMinutes, 90);
  EXPECT_EQ(s.presets[2].breakMinutes, 15);

  s.setWorkMinutes(500);
  s.setBreakMinutes(0);
  EXPECT_EQ(s.workMinutes(), 120);
  EXPECT_EQ(s.breakMinutes(), 1);
  s.setBreakMinutes(500);
  EXPECT_EQ(s.breakMinutes(), 60);
  s.setWorkMinutes(0);
  EXPECT_EQ(s.workMinutes(), 1);
}

TEST(PomodoroSettings, EditsSurviveSwitchingAwayAndBack) {
  PomodoroSettings s;
  s.setWorkMinutes(30);
  s.selectPreset(2);
  s.selectPreset(0);
  EXPECT_EQ(s.workMinutes(), 30);
}

TEST(PomodoroSettings, ClampsTheSelectedIndexOnRestore) {
  PomodoroSettings s;
  s.selected = 7;  // bypasses the setters on purpose
  uint8_t record[PomodoroSettings::kRecordSize];
  s.serialise(record);

  PomodoroSettings loaded;
  ASSERT_TRUE(PomodoroSettings::restore(record, sizeof(record), loaded));
  EXPECT_EQ(loaded.selected, 2);
}

// Builds a version-1 record the way the old firmware wrote it: 16 bytes, FNV-1a checksum last.
void makeV1Record(uint8_t (&record)[16], const bool soundOn, const uint16_t work, const uint16_t rest,
                  const uint8_t repeats) {
  std::fill(record, record + 16, static_cast<uint8_t>(0));
  record[0] = 1;
  record[1] = soundOn ? 1 : 0;
  record[2] = static_cast<uint8_t>(work & 0xFF);
  record[3] = static_cast<uint8_t>(work >> 8);
  record[4] = static_cast<uint8_t>(rest & 0xFF);
  record[5] = static_cast<uint8_t>(rest >> 8);
  record[6] = repeats;
  uint32_t hash = 2166136261u;
  for (size_t i = 0; i < 12; i++) {
    hash ^= record[i];
    hash *= 16777619u;
  }
  for (int i = 0; i < 4; i++) record[12 + i] = static_cast<uint8_t>((hash >> (8 * i)) & 0xFF);
}

TEST(PomodoroSettings, V1RecordMigratesIntoTheSelectedFirstPreset) {
  uint8_t record[16];
  makeV1Record(record, false, 40, 7, 6);

  PomodoroSettings loaded;
  loaded.selectPreset(2);
  ASSERT_TRUE(PomodoroSettings::restore(record, sizeof(record), loaded));
  EXPECT_EQ(loaded.selected, 0);
  EXPECT_EQ(loaded.presets[0].workMinutes, 40);
  EXPECT_EQ(loaded.presets[0].breakMinutes, 7);
  EXPECT_EQ(loaded.presets[1].workMinutes, 50);
  EXPECT_EQ(loaded.presets[1].breakMinutes, 10);
  EXPECT_EQ(loaded.presets[2].workMinutes, 90);
  EXPECT_EQ(loaded.presets[2].breakMinutes, 15);
  EXPECT_FALSE(loaded.soundOn);
  EXPECT_EQ(loaded.soundRepeats, 6);
}

TEST(PomodoroSettings, V1RecordWithoutRepeatsGetsTheDefaultCount) {
  uint8_t record[16];
  makeV1Record(record, true, 25, 5, 0);

  PomodoroSettings loaded;
  ASSERT_TRUE(PomodoroSettings::restore(record, sizeof(record), loaded));
  EXPECT_TRUE(loaded.soundOn);
  EXPECT_EQ(loaded.soundRepeats, PomodoroSettings::kDefaultSoundRepeats);
}

TEST(PomodoroSettings, V1RecordWithBadChecksumResetsToDefaults) {
  uint8_t record[16];
  makeV1Record(record, true, 40, 7, 3);
  record[2] ^= 0x01;

  PomodoroSettings loaded;
  loaded.selectPreset(1);
  EXPECT_FALSE(PomodoroSettings::restore(record, sizeof(record), loaded));
  EXPECT_EQ(loaded.selected, 0);
  EXPECT_EQ(loaded.workMinutes(), 25);
}

TEST(PomodoroSettings, WrongSizeForTheVersionResetsToDefaults) {
  PomodoroSettings s;
  uint8_t record[PomodoroSettings::kRecordSize];
  s.serialise(record);
  PomodoroSettings loaded;
  loaded.selectPreset(1);
  EXPECT_FALSE(PomodoroSettings::restore(record, 16, loaded));  // a v2 record cut to the v1 size
  EXPECT_EQ(loaded.selected, 0);

  uint8_t v1[16];
  makeV1Record(v1, true, 25, 5, 3);
  uint8_t padded[PomodoroSettings::kRecordSize] = {};
  std::copy(v1, v1 + 16, padded);
  EXPECT_FALSE(PomodoroSettings::restore(padded, sizeof(padded), loaded));  // v1 bytes at the v2 size
}

}  // namespace
