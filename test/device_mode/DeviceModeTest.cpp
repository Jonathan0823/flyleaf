#include <gtest/gtest.h>

#include "DeviceMode.h"

namespace {
DeviceMode roundTrip(const DeviceMode& in, bool* ok = nullptr) {
  uint8_t record[DeviceMode::kRecordSize];
  in.serialise(record);
  DeviceMode out;
  const bool restored = DeviceMode::restore(record, sizeof(record), out);
  if (ok) *ok = restored;
  return out;
}
}  // namespace

TEST(DeviceModeTest, StartsHandheldAndPortrait) {
  DeviceMode m;
  EXPECT_EQ(m.active(), DeviceModeKind::Handheld);
  EXPECT_FALSE(m.isDeferred());
  EXPECT_EQ(m.effectiveUiOrientation(), ModeOrientation::Portrait);
}

TEST(DeviceModeTest, SwitchWhileIdleAppliesAtOnce) {
  DeviceMode m;
  EXPECT_EQ(m.request(DeviceModeKind::Desk, false), ModeRequestOutcome::Applied);
  EXPECT_EQ(m.active(), DeviceModeKind::Desk);
  EXPECT_FALSE(m.isDeferred());
}

TEST(DeviceModeTest, SwitchWhileReadingDefersUntilReaderCloses) {
  DeviceMode m;
  EXPECT_EQ(m.request(DeviceModeKind::Desk, true), ModeRequestOutcome::Deferred);
  EXPECT_EQ(m.active(), DeviceModeKind::Handheld);
  EXPECT_EQ(m.requested(), DeviceModeKind::Desk);
  EXPECT_TRUE(m.isDeferred());
  EXPECT_TRUE(m.onReaderClosed());
  EXPECT_EQ(m.active(), DeviceModeKind::Desk);
  EXPECT_FALSE(m.isDeferred());
}

TEST(DeviceModeTest, TwoSwitchesWhileReadingResolveToTheLast) {
  DeviceMode m;
  m.request(DeviceModeKind::Desk, true);
  EXPECT_EQ(m.request(DeviceModeKind::Handheld, true), ModeRequestOutcome::Unchanged);
  EXPECT_FALSE(m.isDeferred());
  EXPECT_FALSE(m.onReaderClosed());
  EXPECT_EQ(m.active(), DeviceModeKind::Handheld);

  DeviceMode d;
  d.request(DeviceModeKind::Desk, false);
  d.request(DeviceModeKind::Handheld, true);
  d.request(DeviceModeKind::Desk, true);
  EXPECT_FALSE(d.isDeferred());
  EXPECT_FALSE(d.onReaderClosed());
  EXPECT_EQ(d.active(), DeviceModeKind::Desk);
}

TEST(DeviceModeTest, ReaderCloseWithNothingPendingChangesNothing) {
  DeviceMode m;
  EXPECT_FALSE(m.onReaderClosed());
  EXPECT_EQ(m.active(), DeviceModeKind::Handheld);
}

TEST(DeviceModeTest, UiOrientationFollowsMode) {
  DeviceMode m;
  m.request(DeviceModeKind::Desk, false);
  EXPECT_EQ(m.effectiveUiOrientation(), ModeOrientation::LandscapeCounterClockwise);
  m.request(DeviceModeKind::Handheld, false);
  EXPECT_EQ(m.effectiveUiOrientation(), ModeOrientation::Portrait);
}

TEST(DeviceModeTest, HandheldReadingOrientationKeptThroughDeskRoundTrip) {
  DeviceMode m;
  const ModeOrientation saved = ModeOrientation::LandscapeClockwise;
  EXPECT_EQ(m.readerOrientation(saved), saved);
  m.request(DeviceModeKind::Desk, false);
  EXPECT_EQ(m.readerOrientation(saved), ModeOrientation::LandscapeCounterClockwise);
  m.request(DeviceModeKind::Handheld, false);
  EXPECT_EQ(m.readerOrientation(saved), saved);
}

TEST(DeviceModeTest, DeferredSwitchDoesNotChangeOrientationsYet) {
  DeviceMode m;
  m.request(DeviceModeKind::Desk, true);
  EXPECT_EQ(m.effectiveUiOrientation(), ModeOrientation::Portrait);
  EXPECT_EQ(m.readerOrientation(ModeOrientation::PortraitInverted), ModeOrientation::PortraitInverted);
}

TEST(DeviceModeTest, SerialiseRestoreRoundTrip) {
  DeviceMode m;
  m.request(DeviceModeKind::Desk, false);
  bool ok = false;
  const DeviceMode back = roundTrip(m, &ok);
  EXPECT_TRUE(ok);
  EXPECT_EQ(back.active(), DeviceModeKind::Desk);
  EXPECT_FALSE(back.isDeferred());
}

TEST(DeviceModeTest, DeferredSwitchIsSavedAsTheRequestedMode) {
  DeviceMode m;
  m.request(DeviceModeKind::Desk, true);
  EXPECT_EQ(roundTrip(m).active(), DeviceModeKind::Desk);
}

TEST(DeviceModeTest, UnknownSchemaVersionFallsBackToHandheld) {
  DeviceMode m;
  m.request(DeviceModeKind::Desk, false);
  uint8_t record[DeviceMode::kRecordSize];
  m.serialise(record);
  record[0] = DeviceMode::kSchemaVersion + 1;
  DeviceMode out;
  out.request(DeviceModeKind::Desk, false);
  EXPECT_FALSE(DeviceMode::restore(record, sizeof(record), out));
  EXPECT_EQ(out.active(), DeviceModeKind::Handheld);
}

TEST(DeviceModeTest, CorruptRecordFallsBackToHandheld) {
  DeviceMode m;
  m.request(DeviceModeKind::Desk, false);
  uint8_t record[DeviceMode::kRecordSize];
  m.serialise(record);
  record[1] ^= 0x01;  // checksum no longer matches
  DeviceMode out;
  EXPECT_FALSE(DeviceMode::restore(record, sizeof(record), out));
  EXPECT_EQ(out.active(), DeviceModeKind::Handheld);
}

TEST(DeviceModeTest, WrongSizeOrNullFallsBackToHandheld) {
  DeviceMode m;
  m.request(DeviceModeKind::Desk, false);
  uint8_t record[DeviceMode::kRecordSize];
  m.serialise(record);
  DeviceMode out;
  EXPECT_FALSE(DeviceMode::restore(record, sizeof(record) - 1, out));
  EXPECT_EQ(out.active(), DeviceModeKind::Handheld);
  EXPECT_FALSE(DeviceMode::restore(nullptr, 0, out));
  EXPECT_EQ(out.active(), DeviceModeKind::Handheld);
}

TEST(DeviceModeTest, OutOfRangeModeValueFallsBackToHandheld) {
  uint8_t record[DeviceMode::kRecordSize] = {};
  DeviceMode m;
  m.serialise(record);
  record[1] = 2;
  // Checksum now mismatches too; either way restore must reject it.
  DeviceMode out;
  EXPECT_FALSE(DeviceMode::restore(record, sizeof(record), out));
  EXPECT_EQ(out.active(), DeviceModeKind::Handheld);
}
