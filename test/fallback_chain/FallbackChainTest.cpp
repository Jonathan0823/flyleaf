#include <FallbackChain.h>
#include <gtest/gtest.h>

#include <initializer_list>

namespace {

constexpr int kBuiltIn = 11;
constexpr int kReader = 22;
constexpr uint32_t kHebrew = 0x05D0;
constexpr uint32_t kCjk = 0x4E2D;
constexpr uint32_t kEmoji = 0x1F600;

constexpr int kPrimary = 5;

// built-in covers Hebrew only; reader covers CJK only.
bool covers(int id, uint32_t cp) {
  if (id == kBuiltIn) return cp == kHebrew;
  if (id == kReader) return cp == kCjk;
  return false;
}

template <typename Covers>
int pickString(const int* chain, size_t count, std::initializer_list<uint32_t> cps, Covers cov) {
  fallbackchain::StringPick p(kPrimary, chain, count);
  for (const uint32_t cp : cps) p.add(cp, cov);
  return p.result();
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

TEST(FallbackChainString, PrimaryCoveringEverythingStays) {
  const int chain[] = {kBuiltIn, kReader};
  EXPECT_EQ(pickString(chain, 2, {kHebrew, kCjk}, [](int, uint32_t) { return true; }), kPrimary);
}

TEST(FallbackChainString, SingleScriptMissRoutesToItsFallback) {
  const int chain[] = {kBuiltIn, kReader};
  EXPECT_EQ(pickString(chain, 2, {kHebrew}, covers), kBuiltIn);
  EXPECT_EQ(pickString(chain, 2, {kCjk}, covers), kReader);
}

// Primary covers CJK but lacks Hebrew: a face that covers both wins over the Hebrew-only built-in face.
TEST(FallbackChainString, PrefersEntryCoveringPrimaryCodepointsToo) {
  const int chain[] = {kBuiltIn, kReader};
  const auto cov = [](int id, uint32_t cp) {
    if (id == kPrimary) return cp == kCjk;
    if (id == kBuiltIn) return cp == kHebrew;
    return cp == kHebrew || cp == kCjk;  // reader
  };
  EXPECT_EQ(pickString(chain, 2, {kCjk, kHebrew}, cov), kReader);
}

// Latin-only primary, Hebrew then CJK: the reader covers both, so the string goes there, not to built-in.
TEST(FallbackChainString, MixedScriptsGoToTheFaceCoveringAll) {
  const int chain[] = {kBuiltIn, kReader};
  const auto cov = [](int id, uint32_t cp) {
    if (id == kBuiltIn) return cp == kHebrew;
    if (id == kReader) return cp == kHebrew || cp == kCjk;
    return false;
  };
  EXPECT_EQ(pickString(chain, 2, {kHebrew, kCjk}, cov), kReader);
}

TEST(FallbackChainString, NoFaceCoversAllFallsBackToFirstMiss) {
  const int chain[] = {kBuiltIn, kReader};
  EXPECT_EQ(pickString(chain, 2, {kHebrew, kCjk}, covers), kBuiltIn);
  EXPECT_EQ(pickString(chain, 2, {kCjk, kHebrew}, covers), kReader);
}

TEST(FallbackChainString, NothingCoversKeepsPrimary) {
  const int chain[] = {kBuiltIn, kReader};
  EXPECT_EQ(pickString(chain, 2, {kEmoji}, covers), kPrimary);
}

TEST(FallbackChainString, SettlesOnceNothingCanCoverAll) {
  const int chain[] = {kBuiltIn, kReader};
  fallbackchain::StringPick p(kPrimary, chain, 2);
  p.add(kHebrew, covers);
  EXPECT_FALSE(p.settled());  // built-in still covers everything so far
  p.add(kCjk, covers);
  EXPECT_TRUE(p.settled());
}
