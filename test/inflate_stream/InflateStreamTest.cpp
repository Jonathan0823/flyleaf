#include <BuildScratch.h>
#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstdlib>
#include <cstring>
#include <string>

namespace {
size_t allocationAttempts = 0;
size_t liveAllocations = 0;
size_t failOnAttempt = 0;

void* testMalloc(size_t size) {
  if (++allocationAttempts == failOnAttempt) return nullptr;
  void* result = std::malloc(size);
  if (result) ++liveAllocations;
  return result;
}

void testFree(void* ptr) {
  if (ptr) --liveAllocations;
  std::free(ptr);
}
}  // namespace

// Intercept only InflateStream's allocations, leaving the test runner untouched.
#define malloc testMalloc
#define free testFree
#include "../../lib/miniz/src/InflateStream.cpp"
#undef free
#undef malloc

namespace {
constexpr uint8_t COMPRESSED[] = {
    0xed, 0xc9, 0xb1, 0x09, 0xc0, 0x20, 0x10, 0x00, 0xc0, 0x3e, 0x53, 0xb8, 0x8b, 0x0b, 0x64, 0x05, 0x0b, 0x03, 0x42,
    0x50, 0x78, 0xbf, 0x71, 0xfb, 0x8c, 0x91, 0xe6, 0xae, 0xbd, 0x1a, 0x6b, 0xef, 0x7b, 0x8d, 0x99, 0x65, 0xcc, 0xe7,
    0x6d, 0xd9, 0x4b, 0xf4, 0x8c, 0x73, 0x55, 0x21, 0x84, 0x10, 0x42, 0x08, 0x21, 0x84, 0x10, 0x42, 0x08, 0x21, 0x84,
    0x10, 0x42, 0x08, 0x21, 0x84, 0x10, 0x42, 0x08, 0x21, 0x84, 0x10, 0x42, 0x08, 0x21, 0x84, 0x10, 0x42, 0x08, 0x21,
    0x84, 0x10, 0x42, 0x08, 0x21, 0x84, 0x10, 0x42, 0x08, 0x21, 0x84, 0x10, 0x42, 0x08, 0x21, 0x84, 0x10, 0x42, 0x08,
    0x21, 0x84, 0x10, 0x42, 0x08, 0x21, 0x84, 0x10, 0x42, 0x08, 0x21, 0x84, 0x10, 0x42, 0x08, 0x21, 0x84, 0x10, 0x42,
    0x08, 0x21, 0x84, 0x10, 0x42, 0x08, 0x21, 0x84, 0x10, 0x42, 0x08, 0x21, 0x84, 0x10, 0x42, 0x08, 0x21, 0x84, 0x10,
    0x42, 0x08, 0x21, 0x84, 0x10, 0x42, 0x08, 0x21, 0x84, 0x10, 0x42, 0x08, 0x21, 0x84, 0x10, 0x42, 0x08, 0x21, 0x84,
    0x10, 0x42, 0x08, 0x21, 0x84, 0x10, 0x42, 0x08, 0x21, 0x84, 0x10, 0x42, 0x08, 0x21, 0x84, 0x10, 0x42, 0x08, 0x21,
    0x84, 0x10, 0x42, 0x08, 0x21, 0x84, 0x10, 0x42, 0x08, 0x21, 0x84, 0x10, 0x42, 0x08, 0x21, 0x84, 0x10, 0x42, 0x08,
    0x21, 0x84, 0x10, 0x42, 0x08, 0x21, 0x84, 0x10, 0x42, 0x08, 0x21, 0x84, 0x10, 0x42, 0x08, 0x21, 0x84, 0x10, 0x42,
    0x08, 0x21, 0x84, 0x10, 0x42, 0x08, 0x21, 0x84, 0x10, 0x42, 0x08, 0x21, 0x84, 0x10, 0x42, 0x08, 0x21, 0x84, 0x10,
    0x42, 0x08, 0x21, 0x84, 0x10, 0x42, 0x08, 0x21, 0x84, 0x10, 0x42, 0x08, 0x21, 0x84, 0x10, 0x42, 0x08, 0x21, 0x84,
    0x10, 0x42, 0x08, 0x21, 0x84, 0x10, 0x42, 0x08, 0x21, 0x84, 0x10, 0x42, 0x08, 0x21, 0x84, 0x10, 0x42, 0x08, 0x21,
    0x84, 0x10, 0x42, 0x08, 0x21, 0x84, 0x10, 0x42, 0x08, 0x21, 0x84, 0x10, 0x42, 0x08, 0x21, 0x84, 0x10, 0x42, 0x08,
    0x21, 0xc4, 0xdf, 0xf1, 0x01};
constexpr char LINE[] = "CrossPoint inflate retry\n";
constexpr size_t OUTPUT_SIZE = (sizeof(LINE) - 1) * 4000;

class InflateStreamTest : public ::testing::Test {
 protected:
  alignas(8) inline static std::array<uint8_t, 48000> framebuffer{};

  void SetUp() override {
    allocationAttempts = 0;
    liveAllocations = 0;
    failOnAttempt = 0;
    framebuffer.fill(0);
  }
  void TearDown() override {
    EXPECT_EQ(liveAllocations, 0u);
    buildscratch::reclaim();
  }

  void verifyOutput(InflateStream& stream) {
    stream.setSource(COMPRESSED, sizeof(COMPRESSED));
    std::array<uint8_t, 127> output{};
    size_t total = 0;
    while (total < OUTPUT_SIZE) {
      const size_t wanted = std::min(output.size(), OUTPUT_SIZE - total);
      ASSERT_TRUE(stream.read(output.data(), wanted));
      for (size_t i = 0; i < wanted; ++i) {
        ASSERT_EQ(output[i], static_cast<uint8_t>(LINE[(total + i) % (sizeof(LINE) - 1)]));
      }
      total += wanted;
    }
  }
};

// zlib stream of "CrossPoint adler skip test\n" x 300 (header 78 9c, trailer = Adler-32).
constexpr uint8_t ZLIB_VALID[] = {
    0x78, 0x9c, 0xed, 0xc9, 0xb1, 0x0d, 0x80, 0x30, 0x0c, 0x00, 0xb0, 0x9d, 0x2b, 0xf2, 0x4b, 0x1f, 0xe0, 0x05, 0x24,
    0x3a, 0x54, 0x20, 0x8a, 0x9a, 0xfc, 0x2f, 0x9e, 0x60, 0xb4, 0x57, 0xb7, 0x35, 0x33, 0xf7, 0x39, 0x9e, 0x8a, 0xe3,
    0xbc, 0xfb, 0x8a, 0xbc, 0xc6, 0x1b, 0xd5, 0xb3, 0xb6, 0xa6, 0x94, 0x52, 0x4a, 0x29, 0xa5, 0x94, 0x52, 0x4a, 0x29,
    0xa5, 0x94, 0x52, 0x4a, 0x29, 0xa5, 0x94, 0x52, 0x4a, 0xa9, 0xff, 0xea, 0x03, 0x7b, 0xc3, 0xb5, 0x22};
constexpr char ZLIB_LINE[] = "CrossPoint adler skip test\n";
constexpr size_t ZLIB_OUTPUT_SIZE = (sizeof(ZLIB_LINE) - 1) * 300;

bool inflateZlib(const uint8_t* data, size_t len, InflateStream::Adler32 mode, std::string* out) {
  InflateStream stream;
  if (!stream.init(true)) return false;
  stream.setSource(data, len);
  stream.setZlibWrapped(mode);
  out->assign(ZLIB_OUTPUT_SIZE, '\0');
  return stream.read(reinterpret_cast<uint8_t*>(out->data()), ZLIB_OUTPUT_SIZE);
}

std::string expectedZlibOutput() {
  std::string s;
  for (int i = 0; i < 300; ++i) s += ZLIB_LINE;
  return s;
}

TEST_F(InflateStreamTest, ValidZlibStreamMatchesInBothAdlerModes) {
  std::string verified, skipped;
  ASSERT_TRUE(inflateZlib(ZLIB_VALID, sizeof(ZLIB_VALID), InflateStream::Adler32::Verify, &verified));
  ASSERT_TRUE(inflateZlib(ZLIB_VALID, sizeof(ZLIB_VALID), InflateStream::Adler32::Skip, &skipped));
  EXPECT_EQ(verified, expectedZlibOutput());
  EXPECT_EQ(skipped, verified);
}

TEST_F(InflateStreamTest, CorruptAdlerTrailerFailsVerifyButSkipInflatesSameBytes) {
  std::array<uint8_t, sizeof(ZLIB_VALID)> corrupt{};
  std::copy(std::begin(ZLIB_VALID), std::end(ZLIB_VALID), corrupt.begin());
  corrupt.back() ^= 0xff;
  std::string out;
  EXPECT_FALSE(inflateZlib(corrupt.data(), corrupt.size(), InflateStream::Adler32::Verify, &out));
  ASSERT_TRUE(inflateZlib(corrupt.data(), corrupt.size(), InflateStream::Adler32::Skip, &out));
  EXPECT_EQ(out, expectedZlibOutput());
}

TEST_F(InflateStreamTest, SkipStillFailsOnTruncatedTrailerAndBadHeader) {
  std::string out;
  EXPECT_FALSE(inflateZlib(ZLIB_VALID, sizeof(ZLIB_VALID) - 2, InflateStream::Adler32::Skip, &out));
  std::array<uint8_t, sizeof(ZLIB_VALID)> badHeader{};
  std::copy(std::begin(ZLIB_VALID), std::end(ZLIB_VALID), badHeader.begin());
  badHeader[0] = 0x00;
  EXPECT_FALSE(inflateZlib(badHeader.data(), badHeader.size(), InflateStream::Adler32::Skip, &out));
}

TEST_F(InflateStreamTest, BorrowedFramebufferDecodesAcrossWindowWrapsWithoutHeap) {
  buildscratch::lend(framebuffer.data(), framebuffer.size());
  failOnAttempt = 1;
  for (int pass = 0; pass < 3; ++pass) {
    InflateStream stream;
    ASSERT_TRUE(stream.init(true));
    verifyOutput(stream);
  }
  EXPECT_EQ(allocationAttempts, 0u);
  EXPECT_EQ(buildscratch::claim(framebuffer.size()), framebuffer.data());
  buildscratch::release(framebuffer.data());
}

TEST_F(InflateStreamTest, StateAllocationFailureCanRetry) {
  InflateStream stream;
  failOnAttempt = 1;
  EXPECT_FALSE(stream.init(true));
  EXPECT_EQ(liveAllocations, 0u);
  failOnAttempt = 0;
  ASSERT_TRUE(stream.init(true));
  verifyOutput(stream);
}

TEST_F(InflateStreamTest, WindowAllocationFailureImmediatelyReleasesState) {
  InflateStream stream;
  failOnAttempt = 2;
  EXPECT_FALSE(stream.init(true));
  EXPECT_EQ(liveAllocations, 0u);
  failOnAttempt = 0;
  ASSERT_TRUE(stream.init(true));
  verifyOutput(stream);
}

TEST_F(InflateStreamTest, OccupiedScratchIsNotOverwrittenOnHeapFailure) {
  buildscratch::lend(framebuffer.data(), framebuffer.size());
  ASSERT_EQ(buildscratch::claim(framebuffer.size()), framebuffer.data());
  framebuffer.fill(0xa5);
  InflateStream stream;
  failOnAttempt = 1;
  EXPECT_FALSE(stream.init(true));
  EXPECT_EQ(framebuffer.front(), 0xa5);
  EXPECT_EQ(framebuffer.back(), 0xa5);
  buildscratch::release(framebuffer.data());
  ASSERT_TRUE(stream.init(true));
  verifyOutput(stream);
  EXPECT_EQ(allocationAttempts, 1u);
}
}  // namespace
