#include "ImageOps.h"

#include <cstring>

#include "ImageOpsConfig.h"

#if USE_SIMD_S3_PIE
extern "C" void imageOpsRgb24GrayS3Blocks(const uint8_t* input, uint8_t* output, size_t blocks, const int16_t* weights);
extern "C" void imageOpsBayerSpanS3Blocks(const uint8_t* input, uint8_t* output, size_t blocks, const int8_t* offsets,
                                          const uint8_t* constants);
extern "C" void imageOpsLevelTilePlanesS3(const uint8_t* levels, uint8_t* planes, const uint32_t* masks);
extern "C" void imageOpsPackedTilePlanesS3(const uint8_t* input, uint8_t* planes, const uint32_t* masks);
extern "C" void imageOpsUnpackIndex1S3(const uint8_t*, uint8_t*, size_t, const uint8_t*);
extern "C" void imageOpsUnpackIndex2S3(const uint8_t*, uint8_t*, size_t, const uint8_t*);
extern "C" void imageOpsUnpackIndex4S3(const uint8_t*, uint8_t*, size_t, const uint8_t*);
#endif

namespace imageops {
namespace {

#if USE_SIMD_S3_PIE
bool aligned16(const void* p) { return (reinterpret_cast<uintptr_t>(p) & 15) == 0; }

alignas(16) constexpr int16_t RGB_WEIGHTS[] = {77,   77,   77,   77,   77,   77, 77, 77, -106, -106, -106,
                                               -106, -106, -106, -106, -106, 29, 29, 29, 29,   29,   29,
                                               29,   29,   1,    1,    1,    1,  1,  1,  1,    1};
alignas(16) constexpr int16_t BGR_WEIGHTS[] = {29,   29,   29,   29,   29,   29, 29, 29, -106, -106, -106,
                                               -106, -106, -106, -106, -106, 77, 77, 77, 77,   77,   77,
                                               77,   77,   1,    1,    1,    1,  1,  1,  1,    1};

#define IMAGEOPS_REPEAT_FOUR(a, b, c, d) {a, b, c, d, a, b, c, d, a, b, c, d, a, b, c, d}
alignas(16) constexpr int8_t BAYER_OFFSETS[4][4][16] = {
    {IMAGEOPS_REPEAT_FOUR(-40, 0, -30, 10), IMAGEOPS_REPEAT_FOUR(0, -30, 10, -40),
     IMAGEOPS_REPEAT_FOUR(-30, 10, -40, 0), IMAGEOPS_REPEAT_FOUR(10, -40, 0, -30)},
    {IMAGEOPS_REPEAT_FOUR(20, -20, 30, -10), IMAGEOPS_REPEAT_FOUR(-20, 30, -10, 20),
     IMAGEOPS_REPEAT_FOUR(30, -10, 20, -20), IMAGEOPS_REPEAT_FOUR(-10, 20, -20, 30)},
    {IMAGEOPS_REPEAT_FOUR(-25, 15, -35, 5), IMAGEOPS_REPEAT_FOUR(15, -35, 5, -25),
     IMAGEOPS_REPEAT_FOUR(-35, 5, -25, 15), IMAGEOPS_REPEAT_FOUR(5, -25, 15, -35)},
    {IMAGEOPS_REPEAT_FOUR(35, -5, 25, -15), IMAGEOPS_REPEAT_FOUR(-5, 25, -15, 35),
     IMAGEOPS_REPEAT_FOUR(25, -15, 35, -5), IMAGEOPS_REPEAT_FOUR(-15, 35, -5, 25)}};
#undef IMAGEOPS_REPEAT_FOUR
alignas(16) constexpr uint8_t BAYER_CONSTANTS[32] = {128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128,
                                                     128, 128, 128, 128, 128, 3,   3,   3,   3,   3,   3,
                                                     3,   3,   3,   3,   3,   3,   3,   3,   3,   3};

alignas(16) constexpr uint32_t LEVEL_MASKS[] = {0x000F000F, 0x000F000F, 0x000F000F, 0x000F000F, 0x000000FF, 0x000000FF,
                                                0x000000FF, 0x000000FF, 0x55555555, 0x55555555, 0x55555555, 0x55555555,
                                                0x33333333, 0x33333333, 0x33333333, 0x33333333, 0x0F0F0F0F, 0x0F0F0F0F,
                                                0x0F0F0F0F, 0x0F0F0F0F, 0x00FF00FF, 0x00FF00FF, 0x00FF00FF, 0x00FF00FF};
alignas(16) constexpr uint32_t PACKED_MASKS[] = {0x00330033, 0x00330033, 0x00330033, 0x00330033, 0x00000F0F,
                                                 0x00000F0F, 0x00000F0F, 0x00000F0F, 0x55555555, 0x55555555,
                                                 0x55555555, 0x55555555, 0x33333333, 0x33333333, 0x33333333,
                                                 0x33333333, 0x0F0F0F0F, 0x0F0F0F0F, 0x0F0F0F0F, 0x0F0F0F0F};

alignas(16) constexpr uint8_t INDEX_VALUE_MASK_1BIT[16] = {1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1};
alignas(16) constexpr uint8_t INDEX_VALUE_MASK_2BIT[16] = {3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3};
alignas(16) constexpr uint8_t INDEX_VALUE_MASK_4BIT[16] = {15, 15, 15, 15, 15, 15, 15, 15,
                                                           15, 15, 15, 15, 15, 15, 15, 15};

// count is a positive multiple of eight pixels. The kernel reads input with l32i and writes output with s32i, so both
// pointers need exactly 4-byte alignment (checked here); the weights are 16-byte aligned constants.
void convertRgbBlocks(const uint8_t* input, uint8_t* output, size_t count, const int16_t* weights) {
  if (((reinterpret_cast<uintptr_t>(input) | reinterpret_cast<uintptr_t>(output)) & 3) == 0) {
    imageOpsRgb24GrayS3Blocks(input, output, count / 8, weights);
    return;
  }
  alignas(16) uint8_t packed[48];
  alignas(16) uint8_t gray[16];
  for (size_t x = 0; x < count;) {
    const size_t pixels = count - x < sizeof(gray) ? count - x : sizeof(gray);
    memcpy(packed, input + x * 3, pixels * 3);
    imageOpsRgb24GrayS3Blocks(packed, gray, pixels / 8, weights);
    memcpy(output + x, gray, pixels);
    x += pixels;
  }
}
#endif

void rgbToGrayScalar(const uint8_t* input, uint8_t* output, size_t count, unsigned wFirst, unsigned wLast) {
  for (size_t x = 0; x < count; ++x) {
    output[x] = static_cast<uint8_t>((wFirst * input[x * 3] + 150u * input[x * 3 + 1] + wLast * input[x * 3 + 2]) >> 8);
  }
}

// Shared by both channel orders; only the weights differ.
void graySpan(const uint8_t* input, uint8_t* output, size_t count, const bool bgr) {
  if (count == 0) return;
#if USE_SIMD_S3_PIE
  const size_t vectorCount = count & ~size_t{7};
  if (vectorCount) convertRgbBlocks(input, output, vectorCount, bgr ? BGR_WEIGHTS : RGB_WEIGHTS);
  input += vectorCount * 3;
  output += vectorCount;
  count -= vectorCount;
#endif
  rgbToGrayScalar(input, output, count, bgr ? 29u : 77u, bgr ? 77u : 29u);
}

// planes[c] = low bits of column c, planes[8 + c] = high bits; row 0 is bit 7. levelAt(row, column) is 0..3.
template <typename LevelAt>
void tileToPlanesScalar(uint8_t* planes, LevelAt levelAt) {
  for (int column = 0; column < 8; ++column) {
    uint8_t low = 0, high = 0;
    for (int row = 0; row < 8; ++row) {
      const uint8_t level = levelAt(row, column);
      low |= static_cast<uint8_t>((level & 1) << (7 - row));
      high |= static_cast<uint8_t>((level >> 1) << (7 - row));
    }
    planes[column] = low;
    planes[8 + column] = high;
  }
}

void bayerScalar(const uint8_t* input, uint8_t* output, size_t count, int x, int y) {
  static constexpr uint8_t BAYER[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};
  const auto* row = BAYER[static_cast<unsigned>(y) & 3];
  const unsigned phase = static_cast<unsigned>(x) & 3;
  for (size_t i = 0; i < count; ++i) {
    int adjusted = input[i] + (row[(phase + (i & 3)) & 3] - 8) * 5;
    if (adjusted < 0) adjusted = 0;
    if (adjusted > 255) adjusted = 255;
    output[i] = static_cast<uint8_t>(adjusted >> 6);
  }
}

uint8_t readIndex(const uint8_t* input, size_t first, unsigned bits) {
  const unsigned perByte = 8 / bits;
  return (input[first / perByte] >> (8 - bits - (first % perByte) * bits)) & ((1u << bits) - 1);
}

void unpackScalar(const uint8_t* input, uint8_t* output, size_t count, unsigned bits) {
  const unsigned perByte = 8 / bits;
  const unsigned mask = (1u << bits) - 1;
  while (count >= perByte) {
    const uint8_t value = *input++;
    for (unsigned i = 0; i < perByte; ++i) output[i] = (value >> (8 - bits * (i + 1))) & mask;
    output += perByte;
    count -= perByte;
  }
  for (size_t x = 0; x < count; ++x) output[x] = readIndex(input, x, bits);
}

}  // namespace

void rgb24ToGraySpan(const uint8_t* input, uint8_t* output, size_t count) { graySpan(input, output, count, false); }

void bgr24ToGraySpan(const uint8_t* input, uint8_t* output, size_t count) { graySpan(input, output, count, true); }

void ditherBayer4LevelSpan(const uint8_t* input, uint8_t* output, size_t count, int x, int y) {
  if (count == 0) return;
#if USE_SIMD_S3_PIE
  const auto* offsets = BAYER_OFFSETS[static_cast<unsigned>(y) & 3][static_cast<unsigned>(x) & 3];
  const size_t vectorCount = count & ~size_t{15};
  if (aligned16(input) && aligned16(output)) {
    if (vectorCount != 0) imageOpsBayerSpanS3Blocks(input, output, vectorCount / 16, offsets, BAYER_CONSTANTS);
  } else {
    // PIE vector addresses round down; stage only bytes within the valid span.
    alignas(16) uint8_t inputBlock[64];
    alignas(16) uint8_t outputBlock[64];
    for (size_t i = 0; i < vectorCount;) {
      const size_t bytes = vectorCount - i < sizeof(inputBlock) ? vectorCount - i : sizeof(inputBlock);
      memcpy(inputBlock, input + i, bytes);
      imageOpsBayerSpanS3Blocks(inputBlock, outputBlock, bytes / 16, offsets, BAYER_CONSTANTS);
      memcpy(output + i, outputBlock, bytes);
      i += bytes;
    }
  }
  // vectorCount is a multiple of the four-pixel Bayer period.
  bayerScalar(input + vectorCount, output + vectorCount, count - vectorCount, x, y);
#else
  bayerScalar(input, output, count, x, y);
#endif
}

void levelTile8x8ToPlanes(const uint8_t* levels, uint8_t* planes) {
#if USE_SIMD_S3_PIE
  alignas(16) uint8_t input[64];
  alignas(16) uint8_t output[16];
  const uint8_t* source = levels;
  if (!aligned16(levels)) {
    memcpy(input, levels, sizeof(input));
    source = input;
  }
  uint8_t* destination = aligned16(planes) ? planes : output;
  imageOpsLevelTilePlanesS3(source, destination, LEVEL_MASKS);
  if (destination != planes) memcpy(planes, output, sizeof(output));
#else
  tileToPlanesScalar(planes,
                     [levels](int row, int column) { return static_cast<uint8_t>(levels[row * 8 + column] & 3); });
#endif
}

void packed2BitTile8x8ToPlanes(const uint8_t* const rows[8], uint8_t* planes) {
#if USE_SIMD_S3_PIE
  alignas(16) uint8_t input[16];
  alignas(16) uint8_t output[16];
  for (int row = 0; row < 8; ++row) {
    input[row] = rows[row][0];
    input[8 + row] = rows[row][1];
  }
  uint8_t* destination = aligned16(planes) ? planes : output;
  imageOpsPackedTilePlanesS3(input, destination, PACKED_MASKS);
  if (destination != planes) memcpy(planes, output, sizeof(output));
#else
  tileToPlanesScalar(planes, [rows](int row, int column) {
    return static_cast<uint8_t>((rows[row][column / 4] >> (6 - (column & 3) * 2)) & 3);
  });
#endif
}

void unpackIndexSpan(const uint8_t* input, uint8_t* output, size_t count, IndexDepth depth, size_t first) {
  if (count == 0) return;
  if (depth == IndexDepth::Bits8) {
    memcpy(output, input + first, count);
    return;
  }
  const unsigned bits = static_cast<unsigned>(depth);
  const unsigned perByte = 8 / bits;
  while (count && first % perByte) {
    *output++ = readIndex(input, first++, bits);
    --count;
  }
  input += first / perByte;
#if USE_SIMD_S3_PIE
  using UnpackBlocks = void (*)(const uint8_t*, uint8_t*, size_t, const uint8_t*);
  const uint8_t* mask = INDEX_VALUE_MASK_1BIT;
  UnpackBlocks kernel = imageOpsUnpackIndex1S3;
  if (depth == IndexDepth::Bits2) {
    mask = INDEX_VALUE_MASK_2BIT;
    kernel = imageOpsUnpackIndex2S3;
  } else if (depth == IndexDepth::Bits4) {
    mask = INDEX_VALUE_MASK_4BIT;
    kernel = imageOpsUnpackIndex4S3;
  }
  const size_t perBlock = perByte * 16;
  if (aligned16(input) && aligned16(output)) {
    const size_t blocks = count / perBlock;
    if (blocks != 0) kernel(input, output, blocks, mask);
    input += blocks * 16;
    output += blocks * perBlock;
    count -= blocks * perBlock;
  } else {
    alignas(16) uint8_t packed[16], expanded[128];
    while (count >= perBlock) {
      memcpy(packed, input, sizeof(packed));
      kernel(packed, expanded, 1, mask);
      memcpy(output, expanded, perBlock);
      input += 16;
      output += perBlock;
      count -= perBlock;
    }
  }
#endif
  unpackScalar(input, output, count, bits);
}

void writeLevelSpan(const FramebufferSpan& span, const uint8_t* levels, size_t count) {
  int phyX = span.phyX;
  int phyY = span.phyY;
  for (size_t i = 0; i < count; ++i, phyX += span.stepX, phyY += span.stepY) {
    const unsigned level = levels[i] & 3u;
    if (!((span.drawMask >> level) & 1u)) continue;
    // One unsigned compare drops off-band rows and out-of-frame rows together.
    const int row = phyY - span.originY;
    if (static_cast<unsigned>(row) >= static_cast<unsigned>(span.clipRows)) continue;
    // Likewise one unsigned compare drops columns left of or beyond the physical row.
    if (static_cast<unsigned>(phyX) >= static_cast<unsigned>(span.strideBytes) * 8u) continue;
    uint8_t& byte = span.fb[static_cast<size_t>(row) * span.strideBytes + (static_cast<unsigned>(phyX) >> 3)];
    const uint8_t bit = static_cast<uint8_t>(1u << (7 - (phyX & 7)));
    if ((span.blackMask >> level) & 1u) {
      byte &= static_cast<uint8_t>(~bit);
    } else {
      byte |= bit;
    }
  }
}

void writePackedLevels2Span(const FramebufferSpan& span, const uint8_t* packed, size_t first, size_t count) {
  uint8_t levels[64];
  FramebufferSpan chunk = span;
  while (count) {
    const size_t n = count < sizeof(levels) ? count : sizeof(levels);
    unpackIndexSpan(packed, levels, n, IndexDepth::Bits2, first);
    writeLevelSpan(chunk, levels, n);
    chunk.phyX += chunk.stepX * static_cast<int>(n);
    chunk.phyY += chunk.stepY * static_cast<int>(n);
    first += n;
    count -= n;
  }
}

void storePackedLevels2(uint8_t* row, size_t rowBytes, int localX, const uint8_t* levels, size_t count) {
  const int limit = static_cast<int>(rowBytes * 4);
  size_t i = 0;
  // Drop pixels left of the row.
  if (localX < 0) {
    const size_t skip = static_cast<size_t>(-static_cast<long>(localX));
    if (skip >= count) return;
    i = skip;
    localX = 0;
  }
  for (; i < count && localX < limit; ++i, ++localX) {
    const unsigned shift = 6u - (static_cast<unsigned>(localX) & 3u) * 2u;
    uint8_t& byte = row[static_cast<unsigned>(localX) >> 2];
    byte = static_cast<uint8_t>((byte & ~(3u << shift)) | ((levels[i] & 3u) << shift));
  }
}

void prepareIndexedPalette(const uint8_t* palette, IndexDepth depth, bool hasAlpha, bool retainAlpha, uint8_t* gray,
                           uint8_t* alpha) {
  const unsigned entries = 1u << static_cast<unsigned>(depth);
  for (unsigned index = 0; index < entries; ++index) {
    unsigned value, a = 255;
    if (palette) {
      const auto* rgb = palette + index * 3;
      value = (77u * rgb[0] + 150u * rgb[1] + 29u * rgb[2]) >> 8;
      if (hasAlpha) a = palette[768 + index];
    } else {
      value = index * 255u / (entries - 1);
    }
    gray[index] = static_cast<uint8_t>(retainAlpha ? value : (value * a + 255u * (255u - a)) / 255u);
    alpha[index] = static_cast<uint8_t>(a);
  }
}

}  // namespace imageops
