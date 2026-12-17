#include <gtest/gtest.h>

#include <cstdint>
#include <vector>

#include "lib/GfxRenderer/BitmapHelpers.h"
#include "lib/ImageOps/ImageOps.h"

namespace {
thread_local int rowAllocationToFail = -1;
}

// Fail one row allocation without changing production allocator APIs.
void* operator new[](std::size_t size, const std::nothrow_t&) noexcept {
  if (rowAllocationToFail >= 0 && rowAllocationToFail-- == 0) return nullptr;
  return ::operator new[](size);
}

TEST(AbsoluteGrayscale, DitherersReportScratchAllocationFailure) {
  rowAllocationToFail = 0;
  AtkinsonDitherer failedAtkinson(8);
  rowAllocationToFail = -1;
  EXPECT_FALSE(failedAtkinson.isValid());

  rowAllocationToFail = 0;
  Atkinson1BitDitherer failedOneBit(8);
  rowAllocationToFail = -1;
  EXPECT_FALSE(failedOneBit.isValid());

  rowAllocationToFail = 0;
  FloydSteinbergDitherer failedFloyd(8);
  rowAllocationToFail = -1;
  EXPECT_FALSE(failedFloyd.isValid());
  AtkinsonDitherer atkinson(8);
  Atkinson1BitDitherer oneBit(8);
  FloydSteinbergDitherer floyd(8);
  EXPECT_TRUE(atkinson.isValid());
  EXPECT_TRUE(oneBit.isValid());
  EXPECT_TRUE(floyd.isValid());
}

TEST(AbsoluteGrayscale, FullPlanesIncludeBlackWhiteAndBothGrayLevels) {
  uint8_t planes[2] = {0xff, 0xff};
  for (unsigned p = 0; p < 2; ++p) {
    for (unsigned x = 0; x < 8; ++x) {
      const auto pixel = grayPlanePixel(x % 4, p == 1, true);
      ASSERT_TRUE(pixel.write);
      if (pixel.black)
        planes[p] &= ~(0x80 >> x);
      else
        planes[p] |= 0x80 >> x;
    }
  }
  EXPECT_EQ(planes[0], 0x55);  // black/dark/light/white = 0/1/0/1
  EXPECT_EQ(planes[1], 0x33);  // black/dark/light/white = 0/0/1/1
}

TEST(AbsoluteGrayscale, OverlayStillLeavesBlackAndWhiteToTheBase) {
  uint8_t planes[2] = {0, 0};
  for (unsigned p = 0; p < 2; ++p) {
    for (unsigned x = 0; x < 8; ++x) {
      const auto pixel = grayPlanePixel(x % 4, p == 1, false);
      if (x % 4 == 0 || x % 4 == 3) EXPECT_FALSE(pixel.write);
      if (pixel.write && !pixel.black) planes[p] |= 0x80 >> x;
    }
  }
  EXPECT_EQ(planes[0], 0x44);
  EXPECT_EQ(planes[1], 0x66);
}

TEST(AbsoluteGrayscale, ImageQuantizersRetainFourEvenLevels) {
  for (uint8_t level = 0; level < 4; ++level) {
    AtkinsonDitherer atkinson(1, true);
    FloydSteinbergDitherer floyd(1, true);
    EXPECT_EQ(atkinson.processPixel(level * 85, 0), level);
    EXPECT_EQ(floyd.processPixel(level * 85, 0), level);
  }
  AtkinsonDitherer overlay(1);
  EXPECT_EQ(overlay.processPixel(85, 0), 2);
}

TEST(AbsoluteGrayscale, TransparentPassesRetainBackgroundWithoutClearingBetweenPlanes) {
  // Alternating B/W background, with four opaque pixels and four transparent ones.
  uint8_t frame = 0xaa;
  uint8_t planes[2] = {};
  for (unsigned plane = 0; plane < 2; ++plane) {
    for (unsigned x = 0; x < 4; ++x) {
      const auto pixel = grayPlanePixel(x, plane == 1, true);
      if (pixel.black)
        frame &= ~(0x80 >> x);
      else
        frame |= 0x80 >> x;
    }
    planes[plane] = frame;
  }
  EXPECT_EQ(planes[0], 0x5a);
  EXPECT_EQ(planes[1], 0x3a);
  EXPECT_EQ(planes[0] & 0x0f, 0x0a);
  EXPECT_EQ(planes[1] & 0x0f, 0x0a);
}

// Packed 2bpp rows replayed through the span writer must equal the per-pixel plane writes, in both absolute planes.
TEST(AbsoluteGrayscale, PackedRowReplayEqualsPerPixelPlaneWrites) {
  constexpr int width = 70;
  constexpr int stride = 4;     // 32 physical pixels
  constexpr int physRows = 80;  // portrait: physical y = (physRows - 1) - logical x
  std::vector<uint8_t> packed((width + 3) / 4, 0);
  std::vector<uint8_t> levels(width);
  for (int i = 0; i < width; ++i) {
    levels[i] = static_cast<uint8_t>((i * 7 + i / 3) & 3);
    packed[i >> 2] = static_cast<uint8_t>(packed[i >> 2] | (levels[i] << (6 - (i & 3) * 2)));
  }
  for (const bool msb : {true, false}) {
    uint8_t drawMask = 0, blackMask = 0;
    for (uint8_t level = 0; level < 4; ++level) {
      const auto pixel = grayPlanePixel(level, msb, true);
      if (pixel.write) drawMask = static_cast<uint8_t>(drawMask | (1u << level));
      if (pixel.black) blackMask = static_cast<uint8_t>(blackMask | (1u << level));
    }
    for (const int first : {0, 1, 3, 4, 17}) {
      for (const int count : {1, 5, 31, width - 17}) {
        if (first + count > width) continue;
        std::vector<uint8_t> viaSpan(stride * physRows, 0xAA), viaPixels(stride * physRows, 0xAA);
        const imageops::FramebufferSpan span = {viaSpan.data(),       stride, 0,  physRows, 5,
                                                physRows - 1 - first, 0,      -1, drawMask, blackMask};
        imageops::writePackedLevels2Span(span, packed.data(), first, count);
        for (int i = first; i < first + count; ++i) {
          const auto pixel = grayPlanePixel(levels[i], msb, true);
          if (!pixel.write) continue;
          uint8_t& byte = viaPixels[(physRows - 1 - i) * stride];
          const uint8_t bit = 0x80 >> 5;
          byte = pixel.black ? static_cast<uint8_t>(byte & ~bit) : static_cast<uint8_t>(byte | bit);
        }
        EXPECT_EQ(viaSpan, viaPixels) << "msb=" << msb << " first=" << first << " count=" << count;
      }
    }
  }
}
