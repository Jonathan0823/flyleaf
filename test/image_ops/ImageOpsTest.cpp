#include <gtest/gtest.h>

#include <cstdint>
#include <vector>

#include "ImageOps.h"

// Independent models written from the documented contracts. The same suite runs
// against the vector variants on device builds.
namespace {

uint32_t seed = 12345;
uint8_t next() {
  seed = seed * 1664525u + 1013904223u;
  return static_cast<uint8_t>(seed >> 24);
}

std::vector<uint8_t> noise(size_t n) {
  std::vector<uint8_t> v(n);
  for (auto& b : v) b = next();
  return v;
}

const size_t kWidths[] = {0, 1, 2, 3, 7, 8, 9, 15, 16, 17, 31, 33, 63, 64, 65, 129, 300};

TEST(ImageOpsRgb, MatchesWeightedSumAcrossWidthsAndOffsets) {
  for (size_t n : kWidths) {
    for (size_t off = 0; off < 4; ++off) {
      auto in = noise(n * 3 + off + 1);
      std::vector<uint8_t> rgbOut(n + off + 1, 0xEE), bgrOut(n + off + 1, 0xEE);
      imageops::rgb24ToGraySpan(in.data() + off, rgbOut.data() + off, n);
      imageops::bgr24ToGraySpan(in.data() + off, bgrOut.data() + off, n);
      for (size_t x = 0; x < n; ++x) {
        const uint8_t* p = in.data() + off + x * 3;
        EXPECT_EQ(rgbOut[off + x], (77 * p[0] + 150 * p[1] + 29 * p[2]) >> 8);
        EXPECT_EQ(bgrOut[off + x], (29 * p[0] + 150 * p[1] + 77 * p[2]) >> 8);
      }
      EXPECT_EQ(rgbOut[off + n], 0xEE) << "wrote past the span";
    }
  }
}

TEST(ImageOpsRgb, ExtremesAreExact) {
  const uint8_t white[3] = {255, 255, 255}, black[3] = {0, 0, 0};
  uint8_t out = 7;
  imageops::rgb24ToGraySpan(white, &out, 1);
  EXPECT_EQ(out, 255);
  imageops::rgb24ToGraySpan(black, &out, 1);
  EXPECT_EQ(out, 0);
}

TEST(ImageOpsBayer, MatchesOrderedDitherForEveryPhase) {
  const int bayer[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};
  for (size_t n : kWidths) {
    for (int x0 = 0; x0 < 5; ++x0) {
      for (int y = 0; y < 4; ++y) {
        auto in = noise(n + 1);
        if (n > 2) {
          in[0] = 0;
          in[1] = 255;
        }
        std::vector<uint8_t> out(n + 1, 0xEE);
        imageops::ditherBayer4LevelSpan(in.data(), out.data(), n, x0, y);
        for (size_t i = 0; i < n; ++i) {
          int a = in[i] + (bayer[y][(x0 + i) & 3] - 8) * 5;
          a = a < 0 ? 0 : a > 255 ? 255 : a;
          const int expected = a < 64 ? 0 : a < 128 ? 1 : a < 192 ? 2 : 3;
          ASSERT_EQ(out[i], expected) << "n=" << n << " x0=" << x0 << " y=" << y << " i=" << i;
        }
        EXPECT_EQ(out[n], 0xEE);
      }
    }
  }
}

TEST(ImageOpsBayer, InPlaceMatchesSeparateOutput) {
  auto in = noise(100);
  std::vector<uint8_t> separate(100), inPlace = in;
  imageops::ditherBayer4LevelSpan(in.data(), separate.data(), 100, 3, 2);
  imageops::ditherBayer4LevelSpan(inPlace.data(), inPlace.data(), 100, 3, 2);
  EXPECT_EQ(separate, inPlace);
}

TEST(ImageOpsTiles, LevelTilePutsRowZeroInBitSeven) {
  uint8_t levels[64] = {};
  levels[0 * 8 + 0] = 1;  // row 0, col 0: low bit
  levels[7 * 8 + 0] = 2;  // row 7, col 0: high bit
  levels[3 * 8 + 5] = 3;  // row 3, col 5: both
  uint8_t planes[16] = {};
  imageops::levelTile8x8ToPlanes(levels, planes);
  EXPECT_EQ(planes[0], 0x80);
  EXPECT_EQ(planes[8 + 0], 0x01);
  EXPECT_EQ(planes[5], 0x10);
  EXPECT_EQ(planes[8 + 5], 0x10);
  EXPECT_EQ(planes[1], 0);
}

TEST(ImageOpsTiles, PackedTileEqualsLevelTileOnRandomData) {
  for (int round = 0; round < 50; ++round) {
    uint8_t levels[64];
    uint8_t packed[8][2];
    for (int r = 0; r < 8; ++r) {
      packed[r][0] = packed[r][1] = 0;
      for (int c = 0; c < 8; ++c) {
        levels[r * 8 + c] = next() & 3;
        packed[r][c / 4] |= static_cast<uint8_t>(levels[r * 8 + c] << (6 - (c & 3) * 2));
      }
    }
    const uint8_t* rows[8];
    for (int r = 0; r < 8; ++r) rows[r] = packed[r];
    uint8_t a[17] = {}, b[17] = {};
    imageops::levelTile8x8ToPlanes(levels, a + 1);  // unaligned destination
    imageops::packed2BitTile8x8ToPlanes(rows, b + 1);
    EXPECT_EQ(std::vector<uint8_t>(a, a + 17), std::vector<uint8_t>(b, b + 17));
  }
}

TEST(ImageOpsIndex, UnpackMatchesBitReadAtEveryDepthAndStart) {
  const struct {
    imageops::IndexDepth depth;
    unsigned bits;
  } depths[] = {{imageops::IndexDepth::Bits1, 1},
                {imageops::IndexDepth::Bits2, 2},
                {imageops::IndexDepth::Bits4, 4},
                {imageops::IndexDepth::Bits8, 8}};
  for (const auto& d : depths) {
    for (size_t n : kWidths) {
      for (size_t first = 0; first < 9; ++first) {
        auto in = noise((first + n) * d.bits / 8 + 2);
        std::vector<uint8_t> out(n + 1, 0xEE);
        imageops::unpackIndexSpan(in.data(), out.data(), n, d.depth, first);
        for (size_t i = 0; i < n; ++i) {
          const size_t bit = (first + i) * d.bits;
          const unsigned expected = (in[bit / 8] >> (8 - d.bits - bit % 8)) & ((1u << d.bits) - 1);
          ASSERT_EQ(out[i], expected) << "bits=" << d.bits << " n=" << n << " first=" << first << " i=" << i;
        }
        EXPECT_EQ(out[n], 0xEE);
      }
    }
  }
}

TEST(ImageOpsIndex, PaletteLutCompositesAgainstWhiteUnlessAlphaRetained) {
  std::vector<uint8_t> palette(768 + 256, 0);
  palette[3] = 255;  // index 1: red
  palette[768 + 0] = 255;
  palette[768 + 1] = 0;  // fully transparent
  uint8_t gray[2], alpha[2];
  imageops::prepareIndexedPalette(palette.data(), imageops::IndexDepth::Bits1, true, false, gray, alpha);
  EXPECT_EQ(gray[0], 0);
  EXPECT_EQ(alpha[0], 255);
  EXPECT_EQ(gray[1], 255);  // transparent over white
  EXPECT_EQ(alpha[1], 0);
  imageops::prepareIndexedPalette(palette.data(), imageops::IndexDepth::Bits1, true, true, gray, alpha);
  EXPECT_EQ(gray[1], (77 * 255) >> 8);
}

TEST(ImageOpsIndex, NullPaletteExpandsToFullRange) {
  uint8_t gray[4], alpha[4];
  imageops::prepareIndexedPalette(nullptr, imageops::IndexDepth::Bits2, true, false, gray, alpha);
  EXPECT_EQ(gray[0], 0);
  EXPECT_EQ(gray[1], 85);
  EXPECT_EQ(gray[2], 170);
  EXPECT_EQ(gray[3], 255);
  EXPECT_EQ(alpha[3], 255);
}

}  // namespace
