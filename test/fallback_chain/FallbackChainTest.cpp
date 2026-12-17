#include <gtest/gtest.h>

#include <FallbackChain.h>

namespace {

constexpr int kBuiltIn = 11;
constexpr int kReader = 22;
constexpr uint32_t kHebrew = 0x05D0;
constexpr uint32_t kCjk = 0x4E2D;
constexpr uint32_t kEmoji = 0x1F600;

// built-in covers Hebrew only; reader covers CJK only.
bool covers(int id, uint32_t cp) {
  if (id == kBuiltIn) return cp == kHebrew;
  if (id == kReader) return cp == kCjk;
  return false;
}

}  // namespace

TEST(FallbackChain, ScriptFallbackWinsForItsScript) {
  const int chain[] = {kBuiltIn, kReader};
  EXPECT_EQ(fallbackchain::pick(chain, 2, kHebrew, covers), kBuiltIn);
}

TEST(FallbackChain, CjkFallsThroughToReaderFont) {
  const int chain[] = {kBuiltIn, kReader};
  EXPECT_EQ(fallbackchain::pick(chain, 2, kCjk, covers), kReader);
}

TEST(FallbackChain, UncoveredCodepointPicksNothing) {
  const int chain[] = {kBuiltIn, kReader};
  EXPECT_EQ(fallbackchain::pick(chain, 2, kEmoji, covers), fallbackchain::kNone);
}

TEST(FallbackChain, EmptyChainPicksNothing) {
  EXPECT_EQ(fallbackchain::pick(nullptr, 0, kHebrew, covers), fallbackchain::kNone);
}

TEST(FallbackChain, MissingScriptSlotKeepsReaderFallback) {
  const int chain[] = {fallbackchain::kNone, kReader};
  EXPECT_EQ(fallbackchain::pick(chain, 2, kCjk, covers), kReader);
  EXPECT_EQ(fallbackchain::pick(chain, 2, kHebrew, covers), fallbackchain::kNone);
}

TEST(FallbackChain, FirstCoveringEntryWins) {
  const auto both = [](int, uint32_t) { return true; };
  const int chain[] = {kBuiltIn, kReader};
  EXPECT_EQ(fallbackchain::pick(chain, 2, kCjk, both), kBuiltIn);
}
