#pragma once

#include <HalStorage.h>

#include <cstddef>
#include <cstdint>
#ifdef BOARD_HAS_PSRAM
#include <HalMemory.h>
#else
#include <memory>
#endif

#include "BitmapHelpers.h"

#pragma pack(push, 1)
struct BmpHeader {
  struct {
    uint16_t bfType;
    uint32_t bfSize;
    uint16_t bfReserved1;
    uint16_t bfReserved2;
    uint32_t bfOffBits;
  } fileHeader;
  struct {
    uint32_t biSize;
    int32_t biWidth;
    int32_t biHeight;
    uint16_t biPlanes;
    uint16_t biBitCount;
    uint32_t biCompression;
    uint32_t biSizeImage;
    int32_t biXPelsPerMeter;
    int32_t biYPelsPerMeter;
    uint32_t biClrUsed;
    uint32_t biClrImportant;
  } infoHeader;
  struct RgbQuad {
    uint8_t rgbBlue;
    uint8_t rgbGreen;
    uint8_t rgbRed;
    uint8_t rgbReserved;
  };
  RgbQuad colors[2];
};
#pragma pack(pop)

enum class BmpReaderError : uint8_t {
  Ok = 0,
  FileInvalid,
  SeekStartFailed,

  NotBMP,
  DIBTooSmall,

  BadPlanes,
  UnsupportedBpp,
  UnsupportedCompression,

  BadDimensions,
  ImageTooLarge,
  PaletteTooLarge,

  SeekPixelDataFailed,
  BufferTooSmall,
  OomRowBuffer,
  ShortReadRow,
  OomDitherer,
};

class Bitmap {
 public:
  static const char* errorToString(BmpReaderError err);

  explicit Bitmap(HalFile& file, bool dithering = false, bool originalThresholds = false)
      : file(file), dithering(dithering), originalThresholds(originalThresholds) {}
  ~Bitmap();
  BmpReaderError parseHeaders();
  BmpReaderError readNextRow(uint8_t* data, uint8_t* rowBuffer) const;
  BmpReaderError rewindToData() const;
  // Unprocessed luminance of display-order row y (0 = top); leaves readNextRow()'s dither state alone.
  BmpReaderError readRowGray(int y, uint8_t* gray, uint8_t* rowBuffer) const;
  int getWidth() const { return width; }
  int getHeight() const { return height; }
  bool isTopDown() const { return topDown; }
  bool hasGreyscale() const { return bpp > 1; }
  int getRowBytes() const { return rowBytes; }
  bool is1Bit() const { return bpp == 1; }
  uint16_t getBpp() const { return bpp; }
  uint32_t getDataOffset() const { return bfOffBits; }

  // Read-ahead window size in bytes for sequential readNextRow(); 0 disables it (one SD read per row).
  // Default (kAutoReadAhead) is about 128 rows, capped. Must be set before the first readNextRow().
  static constexpr size_t kAutoReadAhead = SIZE_MAX;
  void setReadAheadBytes(size_t bytes) {
    dropWindow();
    readAheadBytes = bytes;
    windowTried = false;
    window = nullptr;
    windowCap = 0;
  }

 private:
  static uint16_t readLE16(HalFile& f);
  static uint32_t readLE32(HalFile& f);

  // Copies the next rowBytes from the file into rowBuffer, through the read-ahead window when available.
  bool fetchRow(uint8_t* rowBuffer) const;
  void dropWindow() const { windowStart = windowEnd = 0; }

  HalFile& file;
  bool dithering = false;
  bool originalThresholds = false;
  int width = 0;
  int height = 0;
  bool topDown = false;
  uint32_t bfOffBits = 0;
  uint16_t bpp = 0;
  uint32_t colorsUsed = 0;
  bool nativePalette = false;  // true if all palette entries map to native gray levels
  int rowBytes = 0;
  uint8_t paletteLum[256] = {};

  // Dithering state (mutable for const methods)
  mutable int16_t* errorCurRow = nullptr;
  mutable int16_t* errorNextRow = nullptr;
  mutable int prevRowY = -1;  // Track row progression for error propagation

  // Read-ahead window: [windowStart, windowEnd) holds fetched but unconsumed file bytes.
#ifdef BOARD_HAS_PSRAM
  using WindowBuffer = HalMemory::PsramBuffer;
#else
  using WindowBuffer = std::unique_ptr<uint8_t[]>;
#endif
  mutable WindowBuffer window;
  mutable size_t windowCap = 0;
  mutable size_t windowStart = 0;
  mutable size_t windowEnd = 0;
  mutable bool windowTried = false;
  size_t readAheadBytes = kAutoReadAhead;

  mutable AtkinsonDitherer* atkinsonDitherer = nullptr;
  mutable FloydSteinbergDitherer* fsDitherer = nullptr;
};
