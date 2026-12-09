#include <gtest/gtest.h>

#include "activities/network/FileTransferLayout.h"

using filetransferlayout::Box;
using filetransferlayout::landscapeLayout;

namespace {
// Lyra metrics on the 800x480 Sticky: header ends at 94, sub header 48, spacing 16.
constexpr int kWidth = 800;
constexpr int kTop = 10 + 84 + 48 + 16;
constexpr int kBottom = 480;
constexpr int kPad = 20;
constexpr int kGap = 16;
constexpr int kLine = 28;
constexpr int kMaxQr = 198;

bool inside(const Box& b, int left, int top, int right, int bottom) {
  return b.x >= left && b.y >= top && b.x + b.w <= right && b.y + b.h <= bottom;
}

bool overlap(const Box& a, const Box& b) {
  return a.x < b.x + b.w && b.x < a.x + a.w && a.y < b.y + b.h && b.y < a.y + a.h;
}
}  // namespace

TEST(FileTransferLayoutTest, StationQrFitsLeftHalfAndKeepsFullSize) {
  const auto layout = landscapeLayout(false, kWidth, kTop, kBottom, kPad, kGap, kLine, kMaxQr);
  const Box& qr = layout.columns[0].qr;
  EXPECT_EQ(qr.w, kMaxQr);
  EXPECT_EQ(qr.h, kMaxQr);
  EXPECT_TRUE(inside(qr, 0, kTop, kWidth / 2, kBottom));
}

TEST(FileTransferLayoutTest, StationTextColumnSitsRightOfTheQr) {
  const auto layout = landscapeLayout(false, kWidth, kTop, kBottom, kPad, kGap, kLine, kMaxQr);
  EXPECT_FALSE(overlap(layout.columns[0].qr, layout.textColumn));
  EXPECT_TRUE(inside(layout.textColumn, kWidth / 2, kTop, kWidth, kBottom));
}

TEST(FileTransferLayoutTest, StationQrShrinksWhenTheBandIsShort) {
  const auto layout = landscapeLayout(false, kWidth, kTop, kTop + 120, kPad, kGap, kLine, kMaxQr);
  EXPECT_EQ(layout.columns[0].qr.h, 120);
  EXPECT_TRUE(inside(layout.columns[0].qr, 0, kTop, kWidth / 2, kTop + 120));
}

TEST(FileTransferLayoutTest, AccessPointColumnsDoNotOverlapAndStayOnScreen) {
  const auto layout = landscapeLayout(true, kWidth, kTop, kBottom, kPad, kGap, kLine, kMaxQr);
  for (const auto& column : layout.columns) {
    EXPECT_TRUE(inside(column.heading, 0, kTop, kWidth, kBottom));
    EXPECT_TRUE(inside(column.qr, 0, kTop, kWidth, kBottom));
    EXPECT_TRUE(inside(column.caption, 0, kTop, kWidth, kBottom));
    EXPECT_FALSE(overlap(column.heading, column.qr));
    EXPECT_FALSE(overlap(column.qr, column.caption));
  }
  EXPECT_FALSE(overlap(layout.columns[0].qr, layout.columns[1].qr));
  EXPECT_LE(layout.columns[0].qr.x + layout.columns[0].qr.w, kWidth / 2);
  EXPECT_GE(layout.columns[1].qr.x, kWidth / 2);
}

TEST(FileTransferLayoutTest, AccessPointCaptionHasRoomForTwoLines) {
  const auto layout = landscapeLayout(true, kWidth, kTop, kBottom, kPad, kGap, kLine, kMaxQr);
  for (const auto& column : layout.columns) {
    EXPECT_GE(column.caption.h, 2 * kLine);
  }
}

TEST(FileTransferLayoutTest, AccessPointCaptionReservesTheRequestedLinesAndStaysOnScreen) {
  const auto layout = landscapeLayout(true, kWidth, kTop, kBottom, kPad, kGap, kLine, kMaxQr, 4);
  for (const auto& column : layout.columns) {
    EXPECT_GE(column.caption.h, 4 * kLine);
    EXPECT_TRUE(inside(column.caption, 0, kTop, kWidth, kBottom));
    EXPECT_FALSE(overlap(column.qr, column.caption));
  }
}

TEST(FileTransferLayoutTest, AccessPointQrNeverExceedsThePortraitSize) {
  const auto layout = landscapeLayout(true, kWidth, 0, 2000, kPad, kGap, kLine, kMaxQr);
  EXPECT_EQ(layout.columns[0].qr.w, kMaxQr);
  EXPECT_EQ(layout.columns[1].qr.w, kMaxQr);
}

TEST(FileTransferLayoutTest, DegenerateBandProducesEmptyQrNotNegativeSizes) {
  const auto layout = landscapeLayout(true, kWidth, kTop, kTop + 10, kPad, kGap, kLine, kMaxQr);
  EXPECT_EQ(layout.columns[0].qr.w, 0);
  EXPECT_GE(layout.columns[0].caption.h, 0);
}
