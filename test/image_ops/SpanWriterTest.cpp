#include <gtest/gtest.h>

#include <cstdint>
#include <vector>

#include "ImageOps.h"

// Packed-row and framebuffer-span writers, checked against bit-level models
// written from the documented contracts (not from the implementation).
namespace {

constexpr int kStride = 4;  // bytes per physical row (32 pixels)
constexpr int kRows = 20;

uint32_t seed = 777;
uint8_t next() {
  seed = seed * 1664525u + 1013904223u;
  return static_cast<uint8_t>(seed >> 24);
}

bool whiteAt(const std::vector<uint8_t>& fb, int x, int y) { return (fb[y * kStride + (x >> 3)] >> (7 - (x & 7))) & 1; }

imageops::FramebufferSpan portraitSpan(std::vector<uint8_t>& fb, int logicalX, int logicalY, uint8_t draw,
                                       uint8_t black) {
  // Portrait: physical x = logical y, physical y = (rows - 1) - logical x.
  return {fb.data(), kStride, 0, kRows, logicalY, kRows - 1 - logicalX, 0, -1, draw, black};
}

TEST(SpanWriter, PortraitRunDrawsBlackAndWhiteFromTheMasks) {
  // BW mode: levels 0..2 draw black, level 3 is not drawn.
  std::vector<uint8_t> fb(kStride * kRows, 0xFF);
  const uint8_t levels[] = {0, 1, 2, 3, 3, 2, 1, 0};
  imageops::writeLevelSpan(portraitSpan(fb, 4, 9, 0b0111, 0b0111), levels, 8);
  for (int i = 0; i < 8; ++i) {
    EXPECT_EQ(whiteAt(fb, 9, kRows - 1 - (4 + i)), levels[i] == 3) << i;
  }
  int blackPixels = 0;
  for (int y = 0; y < kRows; ++y)
    for (int x = 0; x < 32; ++x) blackPixels += !whiteAt(fb, x, y);
  EXPECT_EQ(blackPixels, 6);
}

TEST(SpanWriter, ColumnsOutsideTheRowAreDroppedNotWrittenToNeighbouringRows) {
  // A run along x on physical row 3 that starts left of the row and ends beyond it.
  const int startX = -3;
  const int runLength = kStride * 8 + 6;
  std::vector<uint8_t> levels(runLength, 0);
  std::vector<uint8_t> fb(kStride * kRows, 0xFF);
  const imageops::FramebufferSpan span{fb.data(), kStride, 0, kRows, startX, 3, 1, 0, 0b0111, 0b0111};
  imageops::writeLevelSpan(span, levels.data(), levels.size());
  for (int y = 0; y < kRows; ++y)
    for (int x = 0; x < kStride * 8; ++x) EXPECT_EQ(whiteAt(fb, x, y), y != 3) << x << "," << y;
}

TEST(SpanWriter, AbsoluteGrayPlanesWriteWhiteAsWellAsBlack) {
  // Absolute MSB plane: levels 0,1 black; 2,3 white; every level drawn.
  std::vector<uint8_t> fb(kStride * kRows, 0x00);
  const uint8_t levels[] = {0, 1, 2, 3};
  imageops::writeLevelSpan(portraitSpan(fb, 0, 0, 0b1111, 0b0011), levels, 4);
  EXPECT_FALSE(whiteAt(fb, 0, kRows - 1));
  EXPECT_FALSE(whiteAt(fb, 0, kRows - 2));
  EXPECT_TRUE(whiteAt(fb, 0, kRows - 3));
  EXPECT_TRUE(whiteAt(fb, 0, kRows - 4));
  // Absolute LSB plane: black for levels 0 and 2.
  std::fill(fb.begin(), fb.end(), 0x00);
  imageops::writeLevelSpan(portraitSpan(fb, 0, 0, 0b1111, 0b0101), levels, 4);
  EXPECT_FALSE(whiteAt(fb, 0, kRows - 1));
  EXPECT_TRUE(whiteAt(fb, 0, kRows - 2));
  EXPECT_FALSE(whiteAt(fb, 0, kRows - 3));
  EXPECT_TRUE(whiteAt(fb, 0, kRows - 4));
}

TEST(SpanWriter, BandWriteEqualsTheMatchingRowsOfAFullFrameWrite) {
  std::vector<uint8_t> levels(kRows);
  for (auto& l : levels) l = next() & 3;
  std::vector<uint8_t> full(kStride * kRows, 0xFF);
  imageops::writeLevelSpan(portraitSpan(full, 0, 5, 0b0111, 0b0111), levels.data(), kRows);

  const int originY = 6, bandRows = 7;
  std::vector<uint8_t> band(kStride * bandRows, 0xFF);
  auto span = portraitSpan(band, 0, 5, 0b0111, 0b0111);
  span.originY = originY;
  span.clipRows = bandRows;
  imageops::writeLevelSpan(span, levels.data(), kRows);
  for (int row = 0; row < bandRows; ++row)
    for (int b = 0; b < kStride; ++b) EXPECT_EQ(band[row * kStride + b], full[(originY + row) * kStride + b]);
}

TEST(SpanWriter, PackedRowReplayMatchesPerPixelWritesForEveryWidthAndStart) {
  const int w = 200;
  std::vector<uint8_t> packed((w + 3) / 4);
  std::vector<uint8_t> levels(w);
  for (int i = 0; i < w; ++i) {
    levels[i] = next() & 3;
    packed[i >> 2] |= static_cast<uint8_t>(levels[i] << (6 - (i & 3) * 2));
  }
  const int rows = 210;
  for (int first : {0, 1, 3, 4, 63, 64, 65}) {
    for (int count : {0, 1, 2, 5, 63, 64, 65, 128, 135}) {
      if (first + count > w) continue;
      std::vector<uint8_t> a(kStride * rows, 0xFF), b(kStride * rows, 0xFF);
      imageops::FramebufferSpan span = {a.data(), kStride, 0, rows, 2, rows - 1 - first, 0, -1, 0b1111, 0b0011};
      imageops::writePackedLevels2Span(span, packed.data(), first, count);
      for (int i = 0; i < count; ++i) {
        const int y = rows - 1 - (first + i);
        const uint8_t bit = 0x80 >> 2;
        if (levels[first + i] < 2)
          b[y * kStride] &= ~bit;
        else
          b[y * kStride] |= bit;
      }
      EXPECT_EQ(a, b) << "first=" << first << " count=" << count;
    }
  }
}

TEST(SpanWriter, StorePackedLevelsKeepsNeighboursAndDropsOutOfRowPixels) {
  const int rowBytes = 5;  // 20 pixels
  for (int localX : {-6, -1, 0, 1, 3, 4, 7, 15, 18, 19, 20, 25}) {
    for (size_t count : {size_t{0}, size_t{1}, size_t{2}, size_t{4}, size_t{9}, size_t{30}}) {
      std::vector<uint8_t> row(rowBytes);
      std::vector<int> model(rowBytes * 4);
      for (int i = 0; i < rowBytes * 4; ++i) model[i] = next() & 3;
      for (int i = 0; i < rowBytes * 4; ++i) row[i >> 2] |= static_cast<uint8_t>(model[i] << (6 - (i & 3) * 2));
      std::vector<uint8_t> levels(count);
      for (auto& l : levels) l = next() & 3;
      for (size_t i = 0; i < count; ++i) {
        const int x = localX + static_cast<int>(i);
        if (x >= 0 && x < rowBytes * 4) model[x] = levels[i];
      }
      imageops::storePackedLevels2(row.data(), rowBytes, localX, levels.data(), count);
      for (int i = 0; i < rowBytes * 4; ++i)
        ASSERT_EQ((row[i >> 2] >> (6 - (i & 3) * 2)) & 3, model[i])
            << "localX=" << localX << " count=" << count << " i=" << i;
    }
  }
}

}  // namespace
