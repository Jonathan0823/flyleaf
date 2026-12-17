#include <gtest/gtest.h>

#include <cstdint>
#include <cstring>
#include <vector>

#include "TtfPrefixSizing.h"

namespace {

constexpr size_t kMiB = 1024 * 1024;

struct Table {
  const char* tag;
  uint32_t offset;
  uint32_t length;
};

void put16(std::vector<uint8_t>& b, size_t at, uint16_t v) {
  b[at] = v >> 8;
  b[at + 1] = v & 0xFF;
}
void put32(std::vector<uint8_t>& b, size_t at, uint32_t v) {
  b[at] = v >> 24;
  b[at + 1] = (v >> 16) & 0xFF;
  b[at + 2] = (v >> 8) & 0xFF;
  b[at + 3] = v & 0xFF;
}

std::vector<uint8_t> directory(const char* magic4, const std::vector<Table>& tables) {
  std::vector<uint8_t> b(12 + 16 * tables.size(), 0);
  std::memcpy(b.data(), magic4, 4);
  put16(b, 4, static_cast<uint16_t>(tables.size()));
  size_t at = 12;
  for (const auto& t : tables) {
    std::memcpy(&b[at], t.tag, 4);
    put32(b, at + 8, t.offset);
    put32(b, at + 12, t.length);
    at += 16;
  }
  return b;
}

const char kTtf[4] = {0, 1, 0, 0};

size_t size(const std::vector<uint8_t>& head, size_t fileLen) {
  return ttfprefix::prefixBytes(head.data(), head.size(), fileLen);
}

}  // namespace

TEST(TtfPrefixSizing, OutlineTableLastSizesToTablesBeforeIt) {
  // cmap ends at 0x3000+100 = 12388 -> rounds up to 16384.
  auto head = directory(kTtf, {{"cmap", 0x3000, 100}, {"head", 0x200, 54}, {"glyf", 0x5000, 4 * kMiB}});
  EXPECT_EQ(size(head, 5 * kMiB), 16384u);
}

TEST(TtfPrefixSizing, TableDirectoryOrderDoesNotMatter) {
  auto head = directory(kTtf, {{"glyf", 0x8000, 2 * kMiB}, {"loca", 0x4000, 0x1000}, {"cmap", 0x200, 0x100}});
  EXPECT_EQ(size(head, 3 * kMiB), 0x5000u);
}

TEST(TtfPrefixSizing, CffOutlineTableCounts) {
  auto head = directory("OTTO", {{"cmap", 0x100, 0x100}, {"CFF ", 0x2000, 3 * kMiB}});
  EXPECT_EQ(size(head, 4 * kMiB), 4096u);
}

TEST(TtfPrefixSizing, OutlineTableNotLastFallsBack) {
  auto head = directory(kTtf, {{"glyf", 0x1000, 0x2000}, {"name", 0x4000, 0x100}});
  EXPECT_EQ(size(head, 2 * kMiB), kMiB);
}

TEST(TtfPrefixSizing, NoOutlineTableFallsBack) {
  auto head = directory(kTtf, {{"cmap", 0x100, 0x100}});
  EXPECT_EQ(size(head, 200 * 1024), 200u * 1024);
}

TEST(TtfPrefixSizing, CollectionFallsBack) {
  auto head = directory("ttcf", {{"glyf", 0x5000, 4 * kMiB}, {"cmap", 0x200, 100}});
  EXPECT_EQ(size(head, 8 * kMiB), kMiB);
}

TEST(TtfPrefixSizing, GarbageHeaderFallsBack) {
  std::vector<uint8_t> head(64, 0xAB);
  EXPECT_EQ(size(head, 3 * kMiB), kMiB);
}

TEST(TtfPrefixSizing, TruncatedDirectoryFallsBack) {
  auto head = directory(kTtf, {{"cmap", 0x200, 100}, {"glyf", 0x5000, 4 * kMiB}});
  head.resize(head.size() - 8);
  EXPECT_EQ(size(head, 5 * kMiB), kMiB);
  EXPECT_EQ(ttfprefix::prefixBytes(head.data(), 5, 5 * kMiB), kMiB);
  EXPECT_EQ(ttfprefix::prefixBytes(nullptr, 0, 5 * kMiB), kMiB);
}

TEST(TtfPrefixSizing, SmallFileIsNeverOverSized) {
  EXPECT_EQ(ttfprefix::prefixBytes(nullptr, 0, 300 * 1024), 300u * 1024);
  auto head = directory(kTtf, {{"cmap", 0x2000, 0x800}, {"glyf", 0x2800, 0x80}});
  EXPECT_EQ(size(head, 0x2880), 0x2880u);  // rounds to 0x3000, clamped to the file length
}

TEST(TtfPrefixSizing, PrefixIsCappedAtOneMiB) {
  auto head = directory(kTtf, {{"cmap", 0x200, 100}, {"GPOS", 2 * kMiB, 0x1000}, {"glyf", 3 * kMiB, 4 * kMiB}});
  EXPECT_EQ(size(head, 8 * kMiB), kMiB);
}

TEST(TtfPrefixSizing, TableRunningPastFileFallsBack) {
  auto head = directory(kTtf, {{"cmap", 0x200, 100}, {"glyf", 0x5000, 0x1000}});
  EXPECT_EQ(size(head, 0x1000), 0x1000u);
}
