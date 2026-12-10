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

TEST(PomodoroSettings, EditingIntoAnExistingPairIsRefused) {
  PomodoroSettings s;  // 25/5, 50/10, 90/15
  s.selectPreset(1);
  EXPECT_EQ(s.setWorkMinutes(25), PomodoroSettings::SetResult::Changed);    // 25/10 is new
  EXPECT_EQ(s.setBreakMinutes(5), PomodoroSettings::SetResult::Duplicate);  // would be 25/5
  EXPECT_EQ(s.workMinutes(), 25);
  EXPECT_EQ(s.breakMinutes(), 10);
  EXPECT_EQ(s.presetCount, 3);
  EXPECT_EQ(s.presets[0].breakMinutes, 5);
  EXPECT_EQ(s.setWorkMinutes(90), PomodoroSettings::SetResult::Changed);
  EXPECT_EQ(s.setBreakMinutes(15), PomodoroSettings::SetResult::Duplicate);  // would be 90/15
  EXPECT_EQ(s.breakMinutes(), 10);
}

TEST(PomodoroSettings, EditingToTheSameValueIsUnchanged) {
  PomodoroSettings s;
  EXPECT_EQ(s.setWorkMinutes(25), PomodoroSettings::SetResult::Unchanged);
  EXPECT_EQ(s.setBreakMinutes(5), PomodoroSettings::SetResult::Unchanged);
  EXPECT_EQ(s.setWorkMinutes(25), PomodoroSettings::SetResult::Unchanged);
  // Clamped to the current value also counts as no change.
  s.setWorkMinutes(500);
  EXPECT_EQ(s.setWorkMinutes(900), PomodoroSettings::SetResult::Unchanged);
  EXPECT_EQ(s.workMinutes(), 120);
}

TEST(PomodoroSettings, EditClampingToTheCurrentValueOfALaterPresetIsUnchanged) {
  PomodoroSettings s;
  s.selectPreset(2);  // 90/15
  EXPECT_EQ(s.setBreakMinutes(15), PomodoroSettings::SetResult::Unchanged);
  s.setBreakMinutes(60);
  EXPECT_EQ(s.setBreakMinutes(500), PomodoroSettings::SetResult::Unchanged);
  EXPECT_EQ(s.breakMinutes(), 60);
  EXPECT_EQ(s.presets[2].workMinutes, 90);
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

// Builds a version-2 record the way the three-slot firmware wrote it: 20 bytes, FNV-1a checksum last.
void makeV2Record(uint8_t (&record)[20], const uint8_t selected, const uint16_t (&lengths)[6]) {
  std::fill(record, record + 20, static_cast<uint8_t>(0));
  record[0] = 2;
  record[1] = 1;
  record[2] = selected;
  record[3] = 4;
  for (size_t i = 0; i < 6; i++) {
    record[4 + i * 2] = static_cast<uint8_t>(lengths[i] & 0xFF);
    record[5 + i * 2] = static_cast<uint8_t>(lengths[i] >> 8);
  }
  uint32_t hash = 2166136261u;
  for (size_t i = 0; i < 16; i++) {
    hash ^= record[i];
    hash *= 16777619u;
  }
  for (int i = 0; i < 4; i++) record[16 + i] = static_cast<uint8_t>((hash >> (8 * i)) & 0xFF);
}

// Recomputes the checksum of a version-3 record after a test edits its bytes.
void refreshChecksum(uint8_t (&record)[PomodoroSettings::kRecordSize]) {
  constexpr size_t kBody = PomodoroSettings::kRecordSize - 4;
  uint32_t hash = 2166136261u;
  for (size_t i = 0; i < kBody; i++) {
    hash ^= record[i];
    hash *= 16777619u;
  }
  for (int i = 0; i < 4; i++) record[kBody + i] = static_cast<uint8_t>((hash >> (8 * i)) & 0xFF);
}

TEST(PomodoroSettings, DefaultsHoldThreePresets) {
  const PomodoroSettings s;
  EXPECT_EQ(s.presetCount, 3);
}

TEST(PomodoroSettings, AddAppendsAndSelects) {
  PomodoroSettings s;
  EXPECT_EQ(s.addPreset(45, 10), PomodoroSettings::AddResult::Added);
  EXPECT_EQ(s.presetCount, 4);
  EXPECT_EQ(s.selected, 3);
  EXPECT_EQ(s.workMinutes(), 45);
  EXPECT_EQ(s.breakMinutes(), 10);
  EXPECT_EQ(s.presets[0].workMinutes, 25);
  EXPECT_EQ(s.presets[2].workMinutes, 90);
}

TEST(PomodoroSettings, AddClampsTheLengths) {
  PomodoroSettings s;
  EXPECT_EQ(s.addPreset(500, 0), PomodoroSettings::AddResult::Added);
  EXPECT_EQ(s.workMinutes(), 120);
  EXPECT_EQ(s.breakMinutes(), 1);
}

TEST(PomodoroSettings, AddingAnExistingPairSelectsItAndAddsNothing) {
  PomodoroSettings s;
  EXPECT_EQ(s.addPreset(50, 10), PomodoroSettings::AddResult::Duplicate);
  EXPECT_EQ(s.presetCount, 3);
  EXPECT_EQ(s.selected, 1);
}

TEST(PomodoroSettings, AddingAPairThatClampsToAnExistingOneIsADuplicate) {
  PomodoroSettings s;
  EXPECT_EQ(s.addPreset(90, 15), PomodoroSettings::AddResult::Duplicate);
  EXPECT_EQ(s.addPreset(1000, 1), PomodoroSettings::AddResult::Added);
  EXPECT_EQ(s.addPreset(5000, 1), PomodoroSettings::AddResult::Duplicate);
  EXPECT_EQ(s.presetCount, 4);
  EXPECT_EQ(s.selected, 3);
}

TEST(PomodoroSettings, AddAtSixChangesNothing) {
  PomodoroSettings s;
  EXPECT_EQ(s.addPreset(10, 1), PomodoroSettings::AddResult::Added);
  EXPECT_EQ(s.addPreset(20, 1), PomodoroSettings::AddResult::Added);
  EXPECT_EQ(s.addPreset(30, 1), PomodoroSettings::AddResult::Added);
  ASSERT_EQ(s.presetCount, 6);
  s.selectPreset(0);
  EXPECT_EQ(s.addPreset(40, 1), PomodoroSettings::AddResult::Full);
  EXPECT_EQ(s.addPreset(10, 1), PomodoroSettings::AddResult::Full);
  EXPECT_EQ(s.presetCount, 6);
  EXPECT_EQ(s.selected, 0);
}

TEST(PomodoroSettings, SelectClampsToTheCurrentCount) {
  PomodoroSettings s;
  s.addPreset(45, 10);
  s.selectPreset(100);
  EXPECT_EQ(s.selected, 3);
  s.selectPreset(2);
  EXPECT_EQ(s.selected, 2);
}

TEST(PomodoroSettings, DeletingSelectsThePresetAbove) {
  PomodoroSettings s;
  s.selectPreset(2);
  EXPECT_EQ(s.deleteSelected(), PomodoroSettings::DeleteResult::Deleted);
  EXPECT_EQ(s.presetCount, 2);
  EXPECT_EQ(s.selected, 1);
  EXPECT_EQ(s.workMinutes(), 50);
  EXPECT_EQ(s.breakMinutes(), 10);
  EXPECT_EQ(s.findPreset(90, 15), -1);
}

TEST(PomodoroSettings, DeletingTheFirstSelectsTheNewFirst) {
  PomodoroSettings s;
  s.selectPreset(0);
  EXPECT_EQ(s.deleteSelected(), PomodoroSettings::DeleteResult::Deleted);
  EXPECT_EQ(s.presetCount, 2);
  EXPECT_EQ(s.selected, 0);
  EXPECT_EQ(s.workMinutes(), 50);
  EXPECT_EQ(s.breakMinutes(), 10);
}

TEST(PomodoroSettings, DeletingAMiddlePresetKeepsTheOrderOfTheRest) {
  PomodoroSettings s;
  s.selectPreset(1);
  EXPECT_EQ(s.deleteSelected(), PomodoroSettings::DeleteResult::Deleted);
  EXPECT_EQ(s.selected, 0);
  EXPECT_EQ(s.presets[0].workMinutes, 25);
  EXPECT_EQ(s.presets[1].workMinutes, 90);
  EXPECT_EQ(s.presets[2].workMinutes, 0);
}

TEST(PomodoroSettings, DeletingTheLastOneChangesNothing) {
  PomodoroSettings s;
  s.selectPreset(2);
  EXPECT_EQ(s.deleteSelected(), PomodoroSettings::DeleteResult::Deleted);
  EXPECT_EQ(s.deleteSelected(), PomodoroSettings::DeleteResult::Deleted);
  EXPECT_EQ(s.presetCount, 1);
  EXPECT_EQ(s.deleteSelected(), PomodoroSettings::DeleteResult::LastOne);
  EXPECT_EQ(s.presetCount, 1);
  EXPECT_EQ(s.selected, 0);
  EXPECT_EQ(s.workMinutes(), 25);
}

TEST(PomodoroSettings, DeleteThenAddWorksAndSurvivesTheRecord) {
  PomodoroSettings s;
  s.deleteSelected();
  EXPECT_EQ(s.addPreset(25, 5), PomodoroSettings::AddResult::Added);
  uint8_t record[PomodoroSettings::kRecordSize];
  s.serialise(record);
  PomodoroSettings loaded;
  ASSERT_TRUE(PomodoroSettings::restore(record, sizeof(record), loaded));
  EXPECT_EQ(loaded.presetCount, 3);
  EXPECT_EQ(loaded.selected, 2);
  EXPECT_EQ(loaded.workMinutes(), 25);
}

TEST(PomodoroSettings, FindPresetReturnsTheIndexOrMinusOne) {
  const PomodoroSettings s;
  EXPECT_EQ(s.findPreset(50, 10), 1);
  EXPECT_EQ(s.findPreset(50, 11), -1);
}

TEST(PomodoroSettings, V3RoundTripsWithOnePresetAndWithSix) {
  PomodoroSettings six;
  six.addPreset(10, 1);
  six.addPreset(20, 2);
  six.addPreset(30, 3);
  six.selectPreset(4);
  uint8_t record[PomodoroSettings::kRecordSize];
  six.serialise(record);
  PomodoroSettings loaded;
  ASSERT_TRUE(PomodoroSettings::restore(record, sizeof(record), loaded));
  EXPECT_EQ(loaded.presetCount, 6);
  EXPECT_EQ(loaded.selected, 4);
  for (size_t i = 0; i < 6; i++) {
    EXPECT_EQ(loaded.presets[i].workMinutes, six.presets[i].workMinutes);
    EXPECT_EQ(loaded.presets[i].breakMinutes, six.presets[i].breakMinutes);
  }

  PomodoroSettings one;
  one.presetCount = 1;
  one.presets[1] = {0, 0};
  one.presets[2] = {0, 0};
  one.presets[0] = {33, 4};
  one.serialise(record);
  ASSERT_TRUE(PomodoroSettings::restore(record, sizeof(record), loaded));
  EXPECT_EQ(loaded.presetCount, 1);
  EXPECT_EQ(loaded.selected, 0);
  EXPECT_EQ(loaded.workMinutes(), 33);
  EXPECT_EQ(loaded.breakMinutes(), 4);
}

TEST(PomodoroSettings, V2RecordLoadsAsThreePresetsWithTheSameSelection) {
  uint8_t record[20];
  const uint16_t lengths[6] = {30, 6, 55, 11, 100, 20};
  makeV2Record(record, 2, lengths);
  PomodoroSettings loaded;
  ASSERT_TRUE(PomodoroSettings::restore(record, sizeof(record), loaded));
  EXPECT_EQ(loaded.presetCount, 3);
  EXPECT_EQ(loaded.selected, 2);
  EXPECT_EQ(loaded.presets[0].workMinutes, 30);
  EXPECT_EQ(loaded.presets[1].breakMinutes, 11);
  EXPECT_EQ(loaded.presets[2].workMinutes, 100);
  EXPECT_EQ(loaded.presets[2].breakMinutes, 20);
  EXPECT_TRUE(loaded.soundOn);
  EXPECT_EQ(loaded.soundRepeats, 4);
}

TEST(PomodoroSettings, V3RecordWithABadCountFallsBackToDefaults) {
  PomodoroSettings s;
  uint8_t record[PomodoroSettings::kRecordSize];
  for (const int count : {0, 7}) {
    s.serialise(record);
    record[4] = static_cast<uint8_t>(count);
    refreshChecksum(record);
    PomodoroSettings loaded;
    loaded.selectPreset(1);
    EXPECT_FALSE(PomodoroSettings::restore(record, sizeof(record), loaded));
    EXPECT_EQ(loaded.presetCount, 3);
    EXPECT_EQ(loaded.selected, 0);
    EXPECT_EQ(loaded.workMinutes(), 25);
  }
}

TEST(PomodoroSettings, V3RecordWithBadChecksumOrVersionFallsBack) {
  PomodoroSettings s;
  s.addPreset(45, 10);
  uint8_t record[PomodoroSettings::kRecordSize];
  s.serialise(record);
  PomodoroSettings loaded;
  record[5] ^= 0x01;
  EXPECT_FALSE(PomodoroSettings::restore(record, sizeof(record), loaded));
  EXPECT_EQ(loaded.presetCount, 3);
  s.serialise(record);
  record[0] = 4;
  refreshChecksum(record);
  EXPECT_FALSE(PomodoroSettings::restore(record, sizeof(record), loaded));
  s.serialise(record);
  EXPECT_FALSE(PomodoroSettings::restore(record, sizeof(record) - 1, loaded));
}

TEST(PomodoroSettings, V3RecordClampsASelectedIndexPastTheCount) {
  PomodoroSettings s;
  uint8_t record[PomodoroSettings::kRecordSize];
  s.serialise(record);
  record[2] = 5;
  refreshChecksum(record);
  PomodoroSettings loaded;
  ASSERT_TRUE(PomodoroSettings::restore(record, sizeof(record), loaded));
  EXPECT_EQ(loaded.presetCount, 3);
  EXPECT_EQ(loaded.selected, 2);
}

TEST(PomodoroSettings, DuplicatesInARecordAreDroppedKeepingTheSelection) {
  PomodoroSettings s;
  s.presetCount = 5;  // bypasses the setters on purpose
  s.presets[0] = {25, 5};
  s.presets[1] = {50, 10};
  s.presets[2] = {50, 10};
  s.presets[3] = {90, 15};
  s.presets[4] = {200, 5};  // clamps to 120/5
  s.selected = 3;
  uint8_t record[PomodoroSettings::kRecordSize];
  s.serialise(record);
  PomodoroSettings loaded;
  ASSERT_TRUE(PomodoroSettings::restore(record, sizeof(record), loaded));
  EXPECT_EQ(loaded.presetCount, 4);
  EXPECT_EQ(loaded.selected, 2);
  EXPECT_EQ(loaded.workMinutes(), 90);
  EXPECT_EQ(loaded.presets[3].workMinutes, 120);

  s.presetCount = 3;
  s.presets[0] = {25, 5};
  s.presets[1] = {25, 5};
  s.presets[2] = {25, 5};
  s.selected = 2;
  s.serialise(record);
  ASSERT_TRUE(PomodoroSettings::restore(record, sizeof(record), loaded));
  EXPECT_EQ(loaded.presetCount, 1);
  EXPECT_EQ(loaded.selected, 0);
}

}  // namespace
