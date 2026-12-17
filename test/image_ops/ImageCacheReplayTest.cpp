#include <gtest/gtest.h>

#include <algorithm>
#include <cstdint>
#include <vector>

#include "Epub/Epub/converters/DitherUtils.h"
#include "ImageOps.h"

// The image cache (.pxc) stores packed 2bpp rows written by storePackedLevels2 and replayed by
// writePackedLevels2Span. A replay must paint exactly what drawing the levels directly paints.
namespace {

uint32_t seed = 4242;
uint8_t next() {
  seed = seed * 1664525u + 1013904223u;
  return static_cast<uint8_t>(seed >> 24);
}

constexpr int kStride = 3;  // 24 physical pixels

imageops::FramebufferSpan portrait(std::vector<uint8_t>& fb, int rows, int logicalY, int firstX, uint8_t draw,
                                   uint8_t black) {
  return {fb.data(), kStride, 0, rows, logicalY, rows - 1 - firstX, 0, -1, draw, black};
}

TEST(ImageCacheReplay, ChunkedCacheWriteThenReplayEqualsDirectDraw) {
  constexpr int width = 300;
  constexpr int rows = width + 4;
  std::vector<uint8_t> levels(width);
  for (auto& l : levels) l = next() & 3;

  // Cache write in 128-pixel chunks, like the row emitter.
  std::vector<uint8_t> packed((width + 3) / 4, 0);
  for (int at = 0; at < width; at += 128) {
    const int n = std::min(128, width - at);
    imageops::storePackedLevels2(packed.data(), packed.size(), at, levels.data() + at, n);
  }

  for (const int colStart : {0, 1, 3, 64, 129}) {
    for (const int colEnd : {colStart, colStart + 1, width - 1, width}) {
      if (colEnd < colStart) continue;
      std::vector<uint8_t> direct(kStride * rows, 0xFF), replay(kStride * rows, 0xFF);
      imageops::writeLevelSpan(portrait(direct, rows, 7, colStart, 0b0111, 0b0111), levels.data() + colStart,
                               static_cast<size_t>(colEnd - colStart));
      imageops::writePackedLevels2Span(portrait(replay, rows, 7, colStart, 0b0111, 0b0111), packed.data(), colStart,
                                       static_cast<size_t>(colEnd - colStart));
      EXPECT_EQ(replay, direct) << colStart << ".." << colEnd;
    }
  }
}

TEST(ImageCacheReplay, StoredLevelsReadBackExactly) {
  std::vector<uint8_t> levels(61);
  for (auto& l : levels) l = next() & 3;
  std::vector<uint8_t> packed((levels.size() + 3) / 4, 0);
  imageops::storePackedLevels2(packed.data(), packed.size(), 0, levels.data(), levels.size());
  for (size_t i = 0; i < levels.size(); ++i) EXPECT_EQ((packed[i >> 2] >> (6 - (i & 3) * 2)) & 3, levels[i]) << i;
}

// A PNG truecolor row is grayed with the 77/150/29 weights and then quantized (plain threshold, or Bayer when
// dithering). The span path must equal the per-pixel formulas it replaced.
TEST(PngTruecolorRow, SpanGrayThenQuantizeEqualsPerPixelFormula) {
  for (const size_t width : {size_t{1}, size_t{7}, size_t{8}, size_t{9}, size_t{33}, size_t{200}}) {
    std::vector<uint8_t> rgb(width * 3);
    for (auto& b : rgb) b = next();
    std::vector<uint8_t> gray(width);
    imageops::rgb24ToGraySpan(rgb.data(), gray.data(), width);

    std::vector<uint8_t> dithered(width);
    imageops::ditherBayer4LevelSpan(gray.data(), dithered.data(), width, 11, 6);
    for (size_t x = 0; x < width; ++x) {
      const uint8_t expectedGray =
          static_cast<uint8_t>((rgb[x * 3] * 77 + rgb[x * 3 + 1] * 150 + rgb[x * 3 + 2] * 29) >> 8);
      ASSERT_EQ(gray[x], expectedGray) << width << ":" << x;
      EXPECT_EQ(dithered[x], applyBayerDither4Level(expectedGray, 11 + static_cast<int>(x), 6)) << width << ":" << x;
    }
  }
}

}  // namespace
