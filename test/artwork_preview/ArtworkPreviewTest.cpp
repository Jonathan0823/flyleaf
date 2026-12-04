#include <Bitmap.h>
#include <HalStorage.h>
#include <gtest/gtest.h>

#include <cstdio>
#include <vector>

#include "util/ArtworkPreview.h"

// The on-device artwork preview draws a BMP only when it is screen-ready, the same rule the sleep screen uses to
// draw /sleep.bmp as-is. Anything else is reported so the File Transfer screen can show an error instead.

namespace {

class ArtworkPreviewTest : public ::testing::Test {
 protected:
  HalFile file;
  void TearDown() override { file.close(); }
};

TEST_F(ArtworkPreviewTest, ScreenSizedTwoBitBmpIsReady) {
  ASSERT_TRUE(file.open(ARTWORK_FIXTURE, "rb"));
  Bitmap bitmap(file);
  EXPECT_EQ(artworkpreview::check(bitmap, file.size(), 480, 800), artworkpreview::Check::Ok);
}

TEST_F(ArtworkPreviewTest, BmpForAnotherOrientationIsNotScreenReady) {
  ASSERT_TRUE(file.open(ARTWORK_FIXTURE, "rb"));
  Bitmap bitmap(file);
  EXPECT_EQ(artworkpreview::check(bitmap, file.size(), 800, 480), artworkpreview::Check::NotScreenReady);
}

TEST_F(ArtworkPreviewTest, NonBmpDataIsInvalid) {
  const char* path = "artwork_preview_garbage.bmp";
  FILE* out = std::fopen(path, "wb");
  ASSERT_NE(out, nullptr);
  std::fputs("this is not a bitmap, just some text in a file", out);
  std::fclose(out);

  ASSERT_TRUE(file.open(path, "rb"));
  Bitmap bitmap(file);
  EXPECT_EQ(artworkpreview::check(bitmap, file.size(), 480, 800), artworkpreview::Check::Invalid);
  std::remove(path);
}

TEST(ArtworkPreviewFileTest, ScreenReadyFileIsOk) {
  EXPECT_EQ(artworkpreview::checkFile(ARTWORK_FIXTURE, 480, 800), artworkpreview::Check::Ok);
}

TEST(ArtworkPreviewFileTest, MissingFileIsReported) {
  EXPECT_EQ(artworkpreview::checkFile("artwork_preview_does_not_exist.bmp", 480, 800),
            artworkpreview::Check::Missing);
}

// A preview cut short (e.g. its last pixel row missing) must never be applied over /sleep.bmp.
TEST(ArtworkPreviewFileTest, TruncatedFileIsRejected) {
  FILE* in = std::fopen(ARTWORK_FIXTURE, "rb");
  ASSERT_NE(in, nullptr);
  std::vector<char> data;
  char buf[4096];
  size_t n;
  while ((n = std::fread(buf, 1, sizeof(buf), in)) > 0) data.insert(data.end(), buf, buf + n);
  std::fclose(in);
  ASSERT_GT(data.size(), 120u);

  const char* path = "artwork_preview_truncated.bmp";
  FILE* out = std::fopen(path, "wb");
  ASSERT_NE(out, nullptr);
  std::fwrite(data.data(), 1, data.size() - 120, out);  // drop the last 2 bpp row (480 px = 120 bytes)
  std::fclose(out);
  EXPECT_EQ(artworkpreview::checkFile(path, 480, 800), artworkpreview::Check::Truncated);
  std::remove(path);
}

TEST(ArtworkPreviewFileTest, WrongOrientationFileIsNotScreenReady) {
  EXPECT_EQ(artworkpreview::checkFile(ARTWORK_FIXTURE, 800, 480), artworkpreview::Check::NotScreenReady);
}

// The page only distinguishes an open preview ("drawing"/"shown") from a closed one.
TEST(ArtworkPreviewStateTest, ClosingReportsClosed) {
  using artworkpreview::State;
  EXPECT_STREQ(artworkpreview::stateName(State::Closed), "closed");
  EXPECT_STREQ(artworkpreview::stateName(State::Closing), "closed");
  EXPECT_STREQ(artworkpreview::stateName(State::Drawing), "drawing");
  EXPECT_STREQ(artworkpreview::stateName(State::Shown), "shown");
}

}  // namespace
