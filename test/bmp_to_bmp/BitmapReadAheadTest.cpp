#include <Bitmap.h>
#include <HalStorage.h>
#include <ImageOps.h>
#include <gtest/gtest.h>

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace {

void put16(std::vector<uint8_t>& b, uint16_t v) {
  b.push_back(static_cast<uint8_t>(v));
  b.push_back(static_cast<uint8_t>(v >> 8));
}
void put32(std::vector<uint8_t>& b, uint32_t v) {
  for (int i = 0; i < 4; ++i) b.push_back(static_cast<uint8_t>(v >> (8 * i)));
}

// Bottom-up BMP with a deterministic pseudo-random pixel payload and a grey ramp palette.
std::vector<uint8_t> makeBmp(int width, int height, int bpp, bool topDown = false) {
  const int rowBytes = (width * bpp + 31) / 32 * 4;
  const uint32_t palette = bpp <= 8 ? (1u << bpp) : 0;
  const uint32_t offset = 54 + palette * 4;
  std::vector<uint8_t> b = {'B', 'M'};
  put32(b, offset + rowBytes * height);
  put32(b, 0);
  put32(b, offset);
  put32(b, 40);
  put32(b, static_cast<uint32_t>(width));
  put32(b, static_cast<uint32_t>(topDown ? -height : height));
  put16(b, 1);
  put16(b, static_cast<uint16_t>(bpp));
  put32(b, 0);
  put32(b, 0);
  put32(b, 0);
  put32(b, 0);
  put32(b, palette);
  put32(b, 0);
  for (uint32_t i = 0; i < palette; ++i) {
    const uint8_t v = static_cast<uint8_t>(i * 255 / (palette - 1));
    b.insert(b.end(), {v, v, v, 0});
  }
  uint32_t s = 12345u + static_cast<uint32_t>(width * 31 + height * 7 + bpp);
  for (int i = 0; i < rowBytes * height; ++i) {
    s = s * 1664525u + 1013904223u;
    b.push_back(static_cast<uint8_t>(s >> 24));
  }
  return b;
}

class ReadAheadTest : public ::testing::Test {
 protected:
  std::filesystem::path path =
      std::filesystem::temp_directory_path() /
      (std::string("flyleaf-bmp-readahead-") + ::testing::UnitTest::GetInstance()->current_test_info()->name());
  void TearDown() override { std::filesystem::remove(path); }
  void store(const std::vector<uint8_t>& bmp) {
    std::ofstream out(path, std::ios::binary);
    out.write(reinterpret_cast<const char*>(bmp.data()), static_cast<std::streamsize>(bmp.size()));
  }
};

struct Rows {
  std::vector<std::vector<uint8_t>> out;
  BmpReaderError end = BmpReaderError::Ok;
};

Rows readAll(const std::filesystem::path& path, size_t readAhead, bool dither, int count = -1) {
  HalFile file;
  EXPECT_TRUE(file.open(path.c_str(), "rb"));
  Bitmap bmp(file, dither);
  bmp.setReadAheadBytes(readAhead);
  Rows r;
  if (bmp.parseHeaders() != BmpReaderError::Ok) {
    ADD_FAILURE();
    return r;
  }
  std::vector<uint8_t> rowBuf(bmp.getRowBytes());
  std::vector<uint8_t> data((bmp.getWidth() + 3) / 4);
  const int n = count < 0 ? bmp.getHeight() : count;
  for (int y = 0; y < n; ++y) {
    r.end = bmp.readNextRow(data.data(), rowBuf.data());
    if (r.end != BmpReaderError::Ok) break;
    r.out.push_back(data);
  }
  return r;
}

}  // namespace

TEST_F(ReadAheadTest, WindowedRowsMatchDirectReadsForEveryDepthAndWidth) {
  for (const int bpp : {1, 2, 4, 8, 24, 32}) {
    for (const int width : {1, 7, 33, 100}) {
      for (const int height : {1, 5, 130, 300}) {
        store(makeBmp(width, height, bpp));
        const Rows direct = readAll(path, 0, false);
        ASSERT_EQ(direct.out.size(), static_cast<size_t>(height));
        for (const size_t window : {Bitmap::kAutoReadAhead, size_t{3} * 4096}) {
          const Rows windowed = readAll(path, window, false);
          EXPECT_EQ(windowed.out, direct.out) << bpp << "bpp " << width << "x" << height;
          EXPECT_EQ(windowed.end, BmpReaderError::Ok);
        }
      }
    }
  }
}

TEST_F(ReadAheadTest, DitheredRowsMatchDirectReads) {
  store(makeBmp(50, 70, 24));
  EXPECT_EQ(readAll(path, Bitmap::kAutoReadAhead, true).out, readAll(path, 0, true).out);
}

TEST_F(ReadAheadTest, RefillKeepsUnconsumedTailWhenWindowIsNotRowAligned) {
  // 24bpp width 10 -> 32 byte rows; a 100 byte window holds 3.125 rows, so every refill straddles a row.
  store(makeBmp(10, 40, 24));
  const Rows direct = readAll(path, 0, false);
  const Rows windowed = readAll(path, 100, false);
  ASSERT_EQ(windowed.out.size(), 40u);
  EXPECT_EQ(windowed.out, direct.out);
}

TEST_F(ReadAheadTest, TruncatedFileFailsAtTheSameRowAsDirectReads) {
  auto bmp = makeBmp(10, 40, 24);
  bmp.resize(bmp.size() - 32 * 5 - 7);  // last partial row missing plus 4 rows
  store(bmp);
  const Rows direct = readAll(path, 0, false);
  const Rows windowed = readAll(path, 100, false);
  EXPECT_EQ(direct.end, BmpReaderError::ShortReadRow);
  EXPECT_EQ(windowed.end, BmpReaderError::ShortReadRow);
  EXPECT_EQ(windowed.out, direct.out);
}

TEST_F(ReadAheadTest, RewindDropsTheWindow) {
  store(makeBmp(33, 20, 24));
  HalFile file;
  ASSERT_TRUE(file.open(path.c_str(), "rb"));
  Bitmap bmp(file);
  ASSERT_EQ(bmp.parseHeaders(), BmpReaderError::Ok);
  std::vector<uint8_t> rowBuf(bmp.getRowBytes());
  std::vector<uint8_t> first(9), again(9), data(9);
  for (int y = 0; y < 6; ++y) {
    ASSERT_EQ(bmp.readNextRow(y == 0 ? first.data() : data.data(), rowBuf.data()), BmpReaderError::Ok);
  }
  ASSERT_EQ(bmp.rewindToData(), BmpReaderError::Ok);
  ASSERT_EQ(bmp.readNextRow(again.data(), rowBuf.data()), BmpReaderError::Ok);
  EXPECT_EQ(again, first);
}

TEST_F(ReadAheadTest, RandomAccessRowDropsTheWindowLikeAnyOtherSeek) {
  store(makeBmp(33, 30, 24));
  auto run = [&](size_t readAhead) {
    HalFile file;
    EXPECT_TRUE(file.open(path.c_str(), "rb"));
    Bitmap bmp(file);
    bmp.setReadAheadBytes(readAhead);
    EXPECT_EQ(bmp.parseHeaders(), BmpReaderError::Ok);
    std::vector<uint8_t> rowBuf(bmp.getRowBytes()), gray(33), data(9);
    std::vector<std::vector<uint8_t>> seen;
    for (int y = 0; y < 3; ++y) {
      EXPECT_EQ(bmp.readNextRow(data.data(), rowBuf.data()), BmpReaderError::Ok);
      seen.push_back(data);
    }
    EXPECT_EQ(bmp.readRowGray(20, gray.data(), rowBuf.data()), BmpReaderError::Ok);
    seen.push_back(gray);
    for (int y = 0; y < 4; ++y) {
      EXPECT_EQ(bmp.readNextRow(data.data(), rowBuf.data()), BmpReaderError::Ok);
      seen.push_back(data);
    }
    return seen;
  };
  EXPECT_EQ(run(Bitmap::kAutoReadAhead), run(0));
}

TEST_F(ReadAheadTest, TooSmallWindowFallsBackToRowByRow) {
  store(makeBmp(33, 12, 24));
  EXPECT_EQ(readAll(path, 10, false).out, readAll(path, 0, false).out);
}

TEST_F(ReadAheadTest, DecodedPackedRowsReplayThroughSpanWritersLikePerPixelWrites) {
  constexpr int width = 33;
  constexpr int height = 12;
  constexpr int stride = 2;     // 16 physical pixels hold the 12 rows
  constexpr int physRows = 40;  // portrait: physical x = row, physical y = (physRows - 1) - column
  for (const int bpp : {1, 2, 4, 8, 24}) {
    store(makeBmp(width, height, bpp));
    const Rows rows = readAll(path, Bitmap::kAutoReadAhead, false);
    ASSERT_EQ(rows.out.size(), static_cast<size_t>(height)) << bpp;
    for (const int first : {0, 1, 5}) {
      std::vector<uint8_t> viaSpan(stride * physRows, 0xFF), viaPixels(stride * physRows, 0xFF);
      for (int y = 0; y < height; ++y) {
        const imageops::FramebufferSpan span = {viaSpan.data(),       stride, 0,  physRows, y,
                                                physRows - 1 - first, 0,      -1, 0b1111,   0b0011};
        imageops::writePackedLevels2Span(span, rows.out[y].data(), first, width - first);
        for (int x = first; x < width; ++x) {
          const int level = (rows.out[y][x >> 2] >> (6 - (x & 3) * 2)) & 3;
          const uint8_t bit = static_cast<uint8_t>(0x80 >> (y & 7));
          uint8_t& byte = viaPixels[(physRows - 1 - x) * stride + (y >> 3)];
          byte = level < 2 ? static_cast<uint8_t>(byte & ~bit) : static_cast<uint8_t>(byte | bit);
        }
      }
      EXPECT_EQ(viaSpan, viaPixels) << bpp << "bpp first=" << first;
    }
  }
}
