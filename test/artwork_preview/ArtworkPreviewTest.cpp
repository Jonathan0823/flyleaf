#include <Bitmap.h>
#include <HalStorage.h>
#include <gtest/gtest.h>

#include <cstdio>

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
  EXPECT_EQ(artworkpreview::check(bitmap, 480, 800), artworkpreview::Check::Ok);
}

TEST_F(ArtworkPreviewTest, BmpForAnotherOrientationIsNotScreenReady) {
  ASSERT_TRUE(file.open(ARTWORK_FIXTURE, "rb"));
  Bitmap bitmap(file);
  EXPECT_EQ(artworkpreview::check(bitmap, 800, 480), artworkpreview::Check::NotScreenReady);
}

TEST_F(ArtworkPreviewTest, NonBmpDataIsInvalid) {
  const char* path = "artwork_preview_garbage.bmp";
  FILE* out = std::fopen(path, "wb");
  ASSERT_NE(out, nullptr);
  std::fputs("this is not a bitmap, just some text in a file", out);
  std::fclose(out);

  ASSERT_TRUE(file.open(path, "rb"));
  Bitmap bitmap(file);
  EXPECT_EQ(artworkpreview::check(bitmap, 480, 800), artworkpreview::Check::Invalid);
  std::remove(path);
}

}  // namespace
