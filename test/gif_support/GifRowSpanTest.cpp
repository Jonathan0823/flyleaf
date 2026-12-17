#include <Epub/Epub/converters/DitherUtils.h>
#include <gtest/gtest.h>

#include <algorithm>
#include <cstdint>
#include <vector>

#include "lib/ImageOps/ImageOps.h"

// The GIF row emitter buffers up to 128 gray pixels, quantizes them as one span and advances x by the chunk length.
// Chunk boundaries must not change a single output level.
namespace {

uint32_t seed = 99;
uint8_t next() {
  seed = seed * 1664525u + 1013904223u;
  return static_cast<uint8_t>(seed >> 24);
}

TEST(GifRowSpan, ChunkedBayerEqualsPerPixelDitherAcrossChunkBoundaries) {
  constexpr int chunk = 128;
  for (const int width : {1, 5, 127, 128, 129, 300}) {
    for (const int firstX : {0, 1, 3, 10}) {
      std::vector<uint8_t> gray(width);
      for (auto& g : gray) g = next();
      std::vector<uint8_t> out(width);
      for (int at = 0; at < width; at += chunk) {
        const int n = std::min(chunk, width - at);
        std::vector<uint8_t> buf(gray.begin() + at, gray.begin() + at + n);
        imageops::ditherBayer4LevelSpan(buf.data(), buf.data(), static_cast<size_t>(n), firstX + at, 9);
        std::copy(buf.begin(), buf.end(), out.begin() + at);
      }
      for (int x = 0; x < width; ++x) {
        ASSERT_EQ(out[x], applyBayerDither4Level(gray[x], firstX + x, 9)) << width << " " << firstX << " " << x;
      }
    }
  }
}

}  // namespace
