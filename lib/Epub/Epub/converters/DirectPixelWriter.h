#pragma once

#include <BitmapHelpers.h>
#include <GfxRenderer.h>
#include <HalDisplay.h>
#include <ImageOps.h>
#include <stdint.h>

#include <cassert>
#include <cstring>

// Direct framebuffer writer that eliminates per-pixel overhead from the image
// rendering hot path.  Pre-computes orientation transform as linear coefficients
// and caches render-mode state so the inner loop is: one multiply, one add,
// one shift, and one AND per pixel — no branches, no method calls.
//
// Caller is responsible for ensuring (outX, outY) are within screen bounds.
// ImageBlock::render() already validates this before entering the pixel loop,
// and the JPEG/PNG callbacks pre-clamp destination ranges to screen bounds.
struct DirectPixelWriter {
  uint8_t* fb;
  GfxRenderer::RenderMode mode;
  bool absolute = false;
  bool ditherBw = false;       // images on a B/W-only page: dither in BW, skip the gray planes
  uint16_t displayWidthBytes;  // Runtime framebuffer stride (X4: 100, X3: 99)
  // Active write target: for tiled grayscale, fb is the band scratch, originY is
  // the band's top physical row, and clipRows is the band height. Off-band
  // pixels are dropped. With no strip active these collapse to the full frame
  // (originY 0, clipRows panelHeight) so the clip doubles as a bounds guard.
  int originY;
  int clipRows;

  // Orientation is collapsed into a linear transform:
  //   phyX = phyXBase + x * phyXStepX + y * phyXStepY
  //   phyY = phyYBase + x * phyYStepX + y * phyYStepY
  int phyXBase, phyYBase;
  int phyXStepX, phyYStepX;  // per logical-X step
  int phyXStepY, phyYStepY;  // per logical-Y step

  // Row-precomputed: the Y-dependent portion of the physical coords
  int rowPhyXBase, rowPhyYBase;
  int rowLogicalY;

  void init(GfxRenderer& renderer) {
    fb = renderer.getWriteTarget();
    originY = renderer.getWriteOriginY();
    clipRows = renderer.getWriteRows();
    mode = renderer.getRenderMode();
    absolute = renderer.grayPlanesAreAbsolute();
    ditherBw = renderer.imagesDitheredInBw();
    displayWidthBytes = renderer.getDisplayWidthBytes();

    const int phyW = renderer.getDisplayWidth();
    const int phyH = renderer.getDisplayHeight();

    switch (renderer.getOrientation()) {
      case GfxRenderer::Portrait:
        // phyX = y, phyY = (phyH-1) - x
        phyXBase = 0;
        phyYBase = phyH - 1;
        phyXStepX = 0;
        phyYStepX = -1;
        phyXStepY = 1;
        phyYStepY = 0;
        break;
      case GfxRenderer::LandscapeClockwise:
        // phyX = (phyW-1) - x, phyY = (phyH-1) - y
        phyXBase = phyW - 1;
        phyYBase = phyH - 1;
        phyXStepX = -1;
        phyYStepX = 0;
        phyXStepY = 0;
        phyYStepY = -1;
        break;
      case GfxRenderer::PortraitInverted:
        // phyX = (phyW-1) - y, phyY = x
        phyXBase = phyW - 1;
        phyYBase = 0;
        phyXStepX = 0;
        phyYStepX = 1;
        phyXStepY = -1;
        phyYStepY = 0;
        break;
      case GfxRenderer::LandscapeCounterClockwise:
        // phyX = x, phyY = y
        phyXBase = 0;
        phyYBase = 0;
        phyXStepX = 1;
        phyYStepX = 0;
        phyXStepY = 0;
        phyYStepY = 1;
        break;
      default:
        // Fallback to LandscapeCounterClockwise (identity transform)
        phyXBase = 0;
        phyYBase = 0;
        phyXStepX = 1;
        phyYStepX = 0;
        phyXStepY = 0;
        phyYStepY = 1;
        break;
    }
  }

  // Call once per row before the column loop.
  // Pre-computes the Y-dependent portion so writePixel() only needs the X part.
  inline void beginRow(int logicalY) {
    rowLogicalY = logicalY;
    rowPhyXBase = phyXBase + logicalY * phyXStepY;
    rowPhyYBase = phyYBase + logicalY * phyYStepY;
  }

  // For the current row (set via beginRow), narrow [colStart, colEnd) to the
  // columns whose pixels fall inside the active strip band. writePixel() would
  // clip the rest anyway, but on a strip pass that is most of a full-page image
  // (only ~one strip-height worth of columns survive in portrait); skipping them
  // here avoids the per-pixel unpack+transform entirely. For full-frame passes
  // (clipRows == panel height) the range is unchanged. xBase is the logical X of
  // column 0; the band test mirrors writePixel(): 0 <= phyY - originY < clipRows.
  inline void bandColRange(int xBase, int width, int& colStart, int& colEnd) const {
    // init() only ever sets phyYStepX to 0, +1, or -1; the +1/-1 solve below
    // relies on that.
    assert(phyYStepX == 0 || phyYStepX == 1 || phyYStepX == -1);
    colStart = 0;
    colEnd = width;
    if (phyYStepX == 0) {
      // phyY is constant across the row: the whole row is in-band or out.
      const int sy = rowPhyYBase - originY;
      if (static_cast<unsigned>(sy) >= static_cast<unsigned>(clipRows)) colEnd = 0;
      return;
    }
    // phyY = rowPhyYBase + logicalX * phyYStepX (phyYStepX is +1 or -1).
    // Solve originY <= phyY <= originY + clipRows - 1 for logicalX.
    const int loY = originY;
    const int hiY = originY + clipRows - 1;
    int xLo, xHi;
    if (phyYStepX > 0) {
      xLo = loY - rowPhyYBase;
      xHi = hiY - rowPhyYBase;
    } else {
      xLo = rowPhyYBase - hiY;
      xHi = rowPhyYBase - loY;
    }
    const int cs = xLo - xBase;
    const int ce = xHi - xBase + 1;  // exclusive
    if (cs > colStart) colStart = cs;
    if (ce < colEnd) colEnd = ce;
    if (colStart < 0) colStart = 0;
    if (colEnd > width) colEnd = width;
    if (colStart > colEnd) colStart = colEnd;
  }

  // Describe the run of logical pixels starting at logicalX in the current row
  // as a framebuffer span for imageops. Sets drawMask/blackMask from the render
  // mode exactly like writePixel(); returns false when a span cannot be used
  // (per-position B/W dithering) or nothing would be drawn.
  inline bool spanFor(int logicalX, bool writeWhiteInBw, imageops::FramebufferSpan& span) const {
    if (mode == GfxRenderer::BW && ditherBw) return false;
    uint8_t drawMask = 0, blackMask = 0;
    for (uint8_t level = 0; level < 4; ++level) {
      bool draw, state;
      if (mode == GfxRenderer::BW) {
        state = level < 3;
        draw = writeWhiteInBw || state;
      } else if (mode == GfxRenderer::GRAYSCALE_MSB || mode == GfxRenderer::GRAYSCALE_LSB) {
        if (ditherBw) return false;  // the text-AA pass must leave the dithered image as drawn
        const auto pixel = grayPlanePixel(level, mode == GfxRenderer::GRAYSCALE_MSB, absolute);
        draw = pixel.write;
        state = pixel.black;
      } else {
        return false;
      }
      if (draw) drawMask |= static_cast<uint8_t>(1u << level);
      if (state) blackMask |= static_cast<uint8_t>(1u << level);
    }
    if (drawMask == 0) return false;
    span = {fb,
            displayWidthBytes,
            originY,
            clipRows,
            rowPhyXBase + logicalX * phyXStepX,
            rowPhyYBase + logicalX * phyYStepX,
            phyXStepX,
            phyYStepX,
            drawMask,
            blackMask};
    return true;
  }

  // Write count 2-bit levels for logical pixels logicalX.. of the current row.
  // Output is identical to calling writePixel() for each level in order.
  inline void writeSpan(int logicalX, const uint8_t* levels, int count, bool writeWhiteInBw = false) const {
    if (count <= 0) return;
    imageops::FramebufferSpan span;
    if (spanFor(logicalX, writeWhiteInBw, span)) {
      imageops::writeLevelSpan(span, levels, static_cast<size_t>(count));
    } else if (mode == GfxRenderer::BW && ditherBw) {
      for (int i = 0; i < count; ++i) writePixel(logicalX + i, levels[i], writeWhiteInBw);
    }
  }

  // Replay columns [colStart, colEnd) of a packed 2bpp row (column 0 is logical
  // pixel xBase). Output is identical to writePixel() per column.
  inline void writePackedRow2(int xBase, const uint8_t* packed, int colStart, int colEnd) const {
    if (colEnd <= colStart) return;
    imageops::FramebufferSpan span;
    if (spanFor(xBase + colStart, false, span)) {
      imageops::writePackedLevels2Span(span, packed, static_cast<size_t>(colStart),
                                       static_cast<size_t>(colEnd - colStart));
      return;
    }
    if (mode == GfxRenderer::BW && ditherBw) {
      for (int col = colStart; col < colEnd; ++col) {
        writePixel(xBase + col, (packed[col >> 2] >> (6 - (col & 3) * 2)) & 0x03);
      }
    }
  }

  // Write a single 2-bit dithered pixel value to the framebuffer.
  // Must be called after beginRow() for the current row.
  // No bounds checking — caller guarantees coordinates are valid.
  inline void writePixel(int logicalX, uint8_t pixelValue, bool writeWhiteInBw = false) const {
    // Determine whether to draw based on render mode
    bool draw;
    bool state;
    switch (mode) {
      case GfxRenderer::BW:
        if (ditherBw) {
          // 2x2 Bayer cell (0 2 / 3 1): dark gray inks 3 of 4 pixels, light gray 1 of 4.
          static constexpr uint8_t BAYER[4] = {0, 2, 3, 1};
          const uint8_t threshold = BAYER[((rowLogicalY & 1) << 1) | (logicalX & 1)];
          state = pixelValue == 0 || (pixelValue == 1 && threshold < 3) || (pixelValue == 2 && threshold < 1);
        } else {
          state = pixelValue < 3;
        }
        draw = writeWhiteInBw || state;
        break;
      case GfxRenderer::GRAYSCALE_MSB:
      case GfxRenderer::GRAYSCALE_LSB: {
        if (ditherBw) return;  // the text-AA pass must leave the dithered image as drawn
        const auto pixel = grayPlanePixel(pixelValue, mode == GfxRenderer::GRAYSCALE_MSB, absolute);
        draw = pixel.write;
        state = pixel.black;
        break;
      }
      default:
        return;
    }

    if (!draw) return;

    const int phyX = rowPhyXBase + logicalX * phyXStepX;
    const int phyY = rowPhyYBase + logicalX * phyYStepX;

    // Band-local row. The unsigned compare drops both off-band pixels (strip
    // mode) and any out-of-frame row (full-frame mode) in one branch.
    const int sy = phyY - originY;
    if (static_cast<unsigned>(sy) >= static_cast<unsigned>(clipRows)) return;
    // Same for columns: a negative or too-wide phyX must not index outside the row.
    if (static_cast<unsigned>(phyX) >= static_cast<unsigned>(displayWidthBytes) * 8u) return;

    const uint16_t byteIndex = static_cast<uint16_t>(sy * displayWidthBytes + (phyX >> 3));
    const uint8_t bitMask = 1 << (7 - (phyX & 7));

    if (state) {
      fb[byteIndex] &= ~bitMask;  // Clear bit (draw black)
    } else {
      fb[byteIndex] |= bitMask;  // Set bit (draw white)
    }
  }
};

// Direct cache writer that eliminates per-pixel overhead from PixelCache::setPixel().
// Pre-computes row pointer so the inner loop is just byte index + bit manipulation.
//
// The cache buffer is a small streaming band (e.g. 16 rows), not the full image,
// so a band-relative row/column that lands outside it would corrupt adjacent
// heap. This writer therefore bounds-checks every access: beginRow() invalidates
// the row when it falls outside the band, and writePixel() drops out-of-range
// columns. This path only runs during the single decode that populates the
// cache, never on the screen render hot path, so the checks are cheap.
struct DirectCacheWriter {
  uint8_t* buffer;
  int bytesPerRow;
  int bandRows;
  int originX;
  uint8_t* rowPtr;  // Pre-computed for current row; nullptr if row is out of band

  void init(uint8_t* cacheBuffer, int cacheBytesPerRow, int cacheBandRows, int cacheOriginX) {
    buffer = cacheBuffer;
    bytesPerRow = cacheBytesPerRow;
    bandRows = cacheBandRows;
    originX = cacheOriginX;
    rowPtr = nullptr;
  }

  // Call once per row before the column loop. Drops rows outside the band.
  inline void beginRow(int screenY, int cacheOriginY) {
    const int localRow = screenY - cacheOriginY;
    rowPtr = (static_cast<unsigned>(localRow) < static_cast<unsigned>(bandRows))
                 ? buffer + (size_t)localRow * bytesPerRow
                 : nullptr;
  }

  // Write a 2-bit pixel value. Drops the write if the row is out of band or the
  // column is out of range.
  inline void writePixel(int screenX, uint8_t value) const {
    if (!rowPtr) return;
    const int localX = screenX - originX;
    const int byteIdx = localX >> 2;  // localX / 4
    if (static_cast<unsigned>(byteIdx) >= static_cast<unsigned>(bytesPerRow)) return;
    const int bitShift = 6 - (localX & 3) * 2;  // MSB first: pixel 0 at bits 6-7
    rowPtr[byteIdx] = (rowPtr[byteIdx] & ~(0x03 << bitShift)) | ((value & 0x03) << bitShift);
  }

  // Write count levels starting at screenX; same result as writePixel() per level.
  inline void writeSpan(int screenX, const uint8_t* levels, int count) const {
    if (!rowPtr || count <= 0) return;
    imageops::storePackedLevels2(rowPtr, static_cast<size_t>(bytesPerRow), screenX - originX, levels,
                                 static_cast<size_t>(count));
  }
};

// Buffers one row of contiguous, ascending-X gray pixels, quantizes them to four
// levels in place (Bayer span or plain threshold) and hands them to the screen
// and cache writers as spans. beginRow() on both writers must already be done.
struct LevelRowEmitter {
  enum class Quantize : uint8_t { Div85, Shift6 };
  static constexpr int CHUNK = 128;

  const DirectPixelWriter* pw;
  const DirectCacheWriter* cw;  // null when not caching
  bool dither;
  Quantize quantize;
  bool writeWhiteInBw;
  int outY;
  int nextX;
  int count = 0;
  alignas(16) uint8_t buf[CHUNK];

  void begin(const DirectPixelWriter& screen, const DirectCacheWriter* cache, bool useDithering, Quantize q,
             bool whiteInBw, int y, int firstX) {
    pw = &screen;
    cw = cache;
    dither = useDithering;
    quantize = q;
    writeWhiteInBw = whiteInBw;
    outY = y;
    nextX = firstX;
    count = 0;
  }

  inline void push(uint8_t gray) {
    buf[count++] = gray;
    if (count == CHUNK) flush();
  }

  inline void pushSpan(const uint8_t* gray, int n) {
    while (n > 0) {
      const int take = n < CHUNK - count ? n : CHUNK - count;
      memcpy(buf + count, gray, static_cast<size_t>(take));
      count += take;
      gray += take;
      n -= take;
      if (count == CHUNK) flush();
    }
  }

  inline void flush() {
    if (count == 0) return;
    if (dither) {
      imageops::ditherBayer4LevelSpan(buf, buf, static_cast<size_t>(count), nextX, outY);
    } else if (quantize == Quantize::Shift6) {
      for (int i = 0; i < count; ++i) buf[i] >>= 6;
    } else {
      for (int i = 0; i < count; ++i) buf[i] = buf[i] / 85 > 3 ? 3 : buf[i] / 85;
    }
    pw->writeSpan(nextX, buf, count, writeWhiteInBw);
    if (cw) cw->writeSpan(nextX, buf, count);
    nextX += count;
    count = 0;
  }
};
