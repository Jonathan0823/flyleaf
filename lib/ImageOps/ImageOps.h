#pragma once

#include <cstddef>
#include <cstdint>

// Image row kernels with a scalar reference core. On ESP32-S3 builds the same
// functions run PIE vector variants that produce byte-identical output.
// All functions are stateless, allocation-free and need no alignment or padding.
// Not safe while the flash cache is off.
namespace imageops {

// One output byte (0..3) per input gray byte. x/y are absolute logical pixels.
// Exact in-place use is supported; otherwise spans must not overlap.
void ditherBayer4LevelSpan(const uint8_t* input, uint8_t* output, size_t count, int x, int y);

// Convert 64 row-major bytes, each 0..3, to 16 plane bytes:
// planes[c] = low bits of column c, planes[8+c] = high bits; row 0 is bit 7.
void levelTile8x8ToPlanes(const uint8_t* levels, uint8_t* planes);

// Same output as levelTile8x8ToPlanes. Each of the eight row pointers supplies
// two MSB-first packed 2bpp bytes (pixels 0..3 then 4..7).
void packed2BitTile8x8ToPlanes(const uint8_t* const rows[8], uint8_t* planes);

// Read 3*count packed R,G,B bytes and write count gray bytes using
// (77*R + 150*G + 29*B) >> 8. Input/output must not overlap.
void rgb24ToGraySpan(const uint8_t* input, uint8_t* output, size_t count);

// Same contract as rgb24ToGraySpan, but input bytes are B,G,R.
void bgr24ToGraySpan(const uint8_t* input, uint8_t* output, size_t count);

enum class IndexDepth : uint8_t { Bits1 = 1, Bits2 = 2, Bits4 = 4, Bits8 = 8 };

// Read MSB-first packed indices starting at index first; write count byte indices.
void unpackIndexSpan(const uint8_t* input, uint8_t* output, size_t count, IndexDepth depth, size_t first = 0);

// Write 1<<depth entries to each gray/alpha LUT. Palette RGB entries are three
// bytes each; when hasAlpha, alpha entries start at byte 768. Retained alpha
// keeps raw gray; otherwise gray is composited against white. A null palette
// expands indices to 0..255 gray and ignores hasAlpha.
void prepareIndexedPalette(const uint8_t* palette, IndexDepth depth, bool hasAlpha, bool retainAlpha, uint8_t* gray,
                           uint8_t* alpha);

}  // namespace imageops
