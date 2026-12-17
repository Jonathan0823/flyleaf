#include <gtest/gtest.h>

#include "TtfGlyphCachePolicy.h"

using namespace ttfcache;

namespace {

// Small two-tier budget: core 3 glyphs / 30 bytes, overflow 2 glyphs / 20 bytes.
Budget smallTwoTier() {
  Budget b;
  b.coreBytes = 30;
  b.coreGlyphs = 3;
  b.overflowBytes = 20;
  b.overflowGlyphs = 2;
  return b;
}

// Place one glyph the way the font does: decide, prepare, record.
Decision place(RetentionPolicy& p, size_t bytes) {
  const Decision d = p.decide(bytes);
  p.prepare(d);
  p.record(d.tier, bytes);
  return d;
}

}  // namespace

TEST(TtfGlyphCachePolicy, CoreFillsThenBecomesReadOnly) {
  RetentionPolicy p;
  p.configure(smallTwoTier());
  for (int i = 0; i < 3; ++i) {
    const Decision d = place(p, 10);
    EXPECT_EQ(d.tier, Tier::Core);
    EXPECT_FALSE(d.flush);
  }
  EXPECT_FALSE(p.coreSealed());

  const Decision d = place(p, 10);
  EXPECT_EQ(d.tier, Tier::Overflow);
  EXPECT_TRUE(d.sealCore);
  EXPECT_TRUE(p.coreSealed());
  EXPECT_EQ(p.glyphCount(Tier::Core), 3);

  // Later glyphs never go back to core, even tiny ones.
  EXPECT_EQ(place(p, 1).tier, Tier::Overflow);
  EXPECT_EQ(p.glyphCount(Tier::Core), 3);
}

TEST(TtfGlyphCachePolicy, FullOverflowClearsOnlyOverflow) {
  RetentionPolicy p;
  p.configure(smallTwoTier());
  for (int i = 0; i < 3; ++i) place(p, 10);  // core full
  place(p, 10);                              // overflow glyph 1
  place(p, 10);                              // overflow glyph 2 (overflow now full)
  EXPECT_EQ(p.glyphCount(Tier::Overflow), 2);

  const Decision d = place(p, 10);
  EXPECT_EQ(d.tier, Tier::Overflow);
  EXPECT_TRUE(d.flush);
  EXPECT_EQ(p.glyphCount(Tier::Overflow), 1);  // only the new glyph
  EXPECT_EQ(p.usedBytes(Tier::Overflow), 10u);
  EXPECT_EQ(p.glyphCount(Tier::Core), 3);  // core glyphs survive
  EXPECT_EQ(p.usedBytes(Tier::Core), 30u);
}

TEST(TtfGlyphCachePolicy, OverflowFlushesOnBytesToo) {
  RetentionPolicy p;
  p.configure(smallTwoTier());
  for (int i = 0; i < 3; ++i) place(p, 10);
  place(p, 15);
  const Decision d = place(p, 10);  // 15 + 10 > 20 bytes
  EXPECT_TRUE(d.flush);
  EXPECT_EQ(d.tier, Tier::Overflow);
}

TEST(TtfGlyphCachePolicy, VariantBudgetFlushesWhole) {
  RetentionPolicy p;
  p.configure(makeBudget(/*regularFace=*/false, 1024 * 1024, 4096));
  EXPECT_FALSE(p.budget().twoTier());
  EXPECT_EQ(p.budget().coreBytes, kVariantBytes);
  EXPECT_EQ(p.budget().coreGlyphs, kVariantGlyphs);

  for (int i = 0; i < kVariantGlyphs; ++i) {
    const Decision d = place(p, 1);
    EXPECT_EQ(d.tier, Tier::Core);
    EXPECT_FALSE(d.flush);
  }
  const Decision d = place(p, 1);
  EXPECT_EQ(d.tier, Tier::Core);
  EXPECT_TRUE(d.flush);
  EXPECT_EQ(p.glyphCount(Tier::Core), 1);
}

TEST(TtfGlyphCachePolicy, VariantFlushesOnBytes) {
  RetentionPolicy p;
  p.configure(makeBudget(false, 100, 512));
  place(p, 60);
  EXPECT_FALSE(place(p, 40).flush);
  EXPECT_TRUE(place(p, 1).flush);
}

TEST(TtfGlyphCachePolicy, ReconfigureForSizeChangeClearsEverything) {
  RetentionPolicy p;
  p.configure(smallTwoTier());
  for (int i = 0; i < 5; ++i) place(p, 10);
  ASSERT_TRUE(p.coreSealed());

  p.clearAll();
  EXPECT_FALSE(p.coreSealed());
  EXPECT_EQ(p.glyphCount(Tier::Core), 0);
  EXPECT_EQ(p.glyphCount(Tier::Overflow), 0);
  EXPECT_EQ(p.usedBytes(Tier::Core), 0u);
  EXPECT_EQ(p.usedBytes(Tier::Overflow), 0u);
  EXPECT_EQ(place(p, 10).tier, Tier::Core);
}

TEST(TtfGlyphCachePolicy, RegularReaderFaceWithFullBudgetIsTwoTier) {
  const Budget b = makeBudget(true, 1024 * 1024, 4096);
  EXPECT_TRUE(b.twoTier());
  EXPECT_EQ(b.coreBytes, 768u * 1024u);
  EXPECT_EQ(b.coreGlyphs, 3072);
  EXPECT_EQ(b.overflowBytes, 256u * 1024u);
  EXPECT_EQ(b.overflowGlyphs, 1024);
}

TEST(TtfGlyphCachePolicy, SmallRegularBudgetStaysSingleTier) {
  const Budget a = makeBudget(true, 64 * 1024, 512);  // size variants
  EXPECT_FALSE(a.twoTier());
  EXPECT_EQ(a.coreBytes, 64u * 1024u);
  EXPECT_EQ(a.coreGlyphs, 512);

  const Budget b = makeBudget(true, 32 * 1024, 768);  // no-PSRAM boards
  EXPECT_FALSE(b.twoTier());
  EXPECT_EQ(b.coreBytes, 32u * 1024u);
  EXPECT_EQ(b.coreGlyphs, 768);
}

TEST(TtfGlyphCachePolicy, VariantNeverExceedsSmallerBudget) {
  const Budget b = makeBudget(false, 16 * 1024, 384);
  EXPECT_EQ(b.coreBytes, 16u * 1024u);
  EXPECT_EQ(b.coreGlyphs, 384);
}

TEST(TtfGlyphCachePolicy, MaxGlyphBytesIsSmallestTier) {
  RetentionPolicy p;
  p.configure(smallTwoTier());
  EXPECT_EQ(p.maxGlyphBytes(), 20u);
  p.configure(makeBudget(false, 1024 * 1024, 4096));
  EXPECT_EQ(p.maxGlyphBytes(), kVariantBytes);
}
