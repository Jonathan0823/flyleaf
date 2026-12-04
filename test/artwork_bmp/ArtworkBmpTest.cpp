#include <Bitmap.h>
#include <HalStorage.h>
#include <gtest/gtest.h>

#include <cstdint>
#include <vector>

// Cross-check: the golden BMP written by the browser-side artwork encoder must be accepted by the
// firmware's own BMP reader on the draw-as-is path (screen-sized, <= 2 bpp).
//
// Regenerate the fixture after an intentional encoder change:
//   node test/artwork_encoder/generate_golden.js
// Fixture content: 480x800, quadrants top-left black, top-right dark gray, bottom-left light gray,
// bottom-right white.

namespace {

constexpr int kScreenWidth = 480;   // Portrait screen of the Sticky panel (800x480 rotated).
constexpr int kScreenHeight = 800;

class ArtworkBmpTest : public ::testing::Test {
 protected:
  HalFile file;
  void TearDown() override { file.close(); }
};

TEST_F(ArtworkBmpTest, GoldenBmpParsesAndQualifiesForDrawAsIs) {
  ASSERT_TRUE(file.open(ARTWORK_FIXTURE, "rb"));
  Bitmap bitmap(file);
  ASSERT_EQ(bitmap.parseHeaders(), BmpReaderError::Ok);

  // Same condition SleepActivity::renderCustomSleepBmp uses to skip conversion.
  EXPECT_EQ(bitmap.getWidth(), kScreenWidth);
  EXPECT_EQ(bitmap.getHeight(), kScreenHeight);
  EXPECT_EQ(bitmap.getBpp(), 2);
  EXPECT_TRUE(bitmap.isTopDown());
}

TEST_F(ArtworkBmpTest, GoldenBmpSampledPixelsHaveExpectedLevels) {
  ASSERT_TRUE(file.open(ARTWORK_FIXTURE, "rb"));
  Bitmap bitmap(file);
  ASSERT_EQ(bitmap.parseHeaders(), BmpReaderError::Ok);

  std::vector<uint8_t> rowBuffer(bitmap.getRowBytes());
  std::vector<uint8_t> packed((kScreenWidth + 3) / 4);
  auto level = [&](const int x) { return (packed[x / 4] >> (6 - (x % 4) * 2)) & 3; };

  for (int y = 0; y < kScreenHeight; y++) {
    ASSERT_EQ(bitmap.readNextRow(packed.data(), rowBuffer.data()), BmpReaderError::Ok) << "row " << y;
    if (y == 10) {
      EXPECT_EQ(level(10), 0);                   // black
      EXPECT_EQ(level(kScreenWidth - 10), 1);    // dark gray
    }
    if (y == kScreenHeight - 10) {
      EXPECT_EQ(level(10), 2);                   // light gray
      EXPECT_EQ(level(kScreenWidth - 10), 3);    // white
    }
  }
}

TEST_F(ArtworkBmpTest, Golden1BitBmpParsesAndQualifiesForDrawAsIs) {
  ASSERT_TRUE(file.open(ARTWORK_FIXTURE_1BIT, "rb"));
  Bitmap bitmap(file);
  ASSERT_EQ(bitmap.parseHeaders(), BmpReaderError::Ok);

  EXPECT_EQ(bitmap.getWidth(), kScreenWidth);
  EXPECT_EQ(bitmap.getHeight(), kScreenHeight);
  EXPECT_EQ(bitmap.getBpp(), 1);
  EXPECT_LE(bitmap.getBpp(), 2);
  EXPECT_TRUE(bitmap.isTopDown());
}

TEST_F(ArtworkBmpTest, Golden1BitBmpSampledPixelsAreBlackAndWhite) {
  ASSERT_TRUE(file.open(ARTWORK_FIXTURE_1BIT, "rb"));
  Bitmap bitmap(file);
  ASSERT_EQ(bitmap.parseHeaders(), BmpReaderError::Ok);

  std::vector<uint8_t> rowBuffer(bitmap.getRowBytes());
  std::vector<uint8_t> packed((kScreenWidth + 3) / 4);
  for (int y = 0; y < kScreenHeight; y++) {
    ASSERT_EQ(bitmap.readNextRow(packed.data(), rowBuffer.data()), BmpReaderError::Ok) << "row " << y;
    if (y == 10 || y == kScreenHeight - 10) {
      // Reader output is 2-bit packed, pixel 0 in the top bits: black = 0, white = 3.
      auto level = [&](const int x) { return (packed[x / 4] >> (6 - (x % 4) * 2)) & 3; };
      const bool top = y == 10;
      EXPECT_EQ(level(10), top ? 0 : 3);
      EXPECT_EQ(level(kScreenWidth - 10), top ? 3 : 0);
    }
  }
}

}  // namespace
