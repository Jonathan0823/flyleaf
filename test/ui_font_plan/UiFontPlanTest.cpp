#include <gtest/gtest.h>

#include "UiFontPlan.h"

using namespace uifont;

namespace {
PlanInput ttf(uint8_t tier) { return {true, true, true, true, tier}; }

void expectSizes(const Plan& p, uint8_t s, uint8_t b, uint8_t t) {
  EXPECT_EQ(p.sizes.small, s);
  EXPECT_EQ(p.sizes.body, b);
  EXPECT_EQ(p.sizes.title, t);
}
}  // namespace

TEST(UiFontPlan, SharesReaderFaceOnlyForTheSameNonEmptyFamily) {
  EXPECT_TRUE(sharesReaderFace("Lora", "Lora"));
  EXPECT_FALSE(sharesReaderFace("Lora", "Inter"));
  EXPECT_FALSE(sharesReaderFace("Lora", ""));
  EXPECT_FALSE(sharesReaderFace("", ""));
  EXPECT_FALSE(sharesReaderFace("", "Lora"));
  EXPECT_FALSE(sharesReaderFace(nullptr, "Lora"));
  EXPECT_FALSE(sharesReaderFace("Lora", nullptr));
}

TEST(UiFontPlan, BuiltInIsNormalWithRowHiddenForEveryTier) {
  for (uint8_t tier : {kTierSmall, kTierNormal, kTierLarge}) {
    const Plan p = plan({true, false, false, false, tier});
    EXPECT_EQ(p.source, Source::BuiltIn);
    expectSizes(p, 8, 10, 12);
    EXPECT_FALSE(p.showTextSizeRow);
  }
}

TEST(UiFontPlan, TtfGivesTierSizesWithRowShown) {
  Plan p = plan(ttf(kTierSmall));
  EXPECT_EQ(p.source, Source::Ttf);
  expectSizes(p, 7, 9, 11);
  EXPECT_TRUE(p.showTextSizeRow);
  p = plan(ttf(kTierNormal));
  expectSizes(p, 8, 10, 12);
  EXPECT_TRUE(p.showTextSizeRow);
  p = plan(ttf(kTierLarge));
  expectSizes(p, 10, 12, 14);
  EXPECT_TRUE(p.showTextSizeRow);
}

TEST(UiFontPlan, OutOfRangeTierReadsAsNormal) {
  const Plan p = plan(ttf(200));
  EXPECT_EQ(p.source, Source::Ttf);
  expectSizes(p, 8, 10, 12);
  expectSizes(plan({true, false, false, false, 200}), 8, 10, 12);
}

TEST(UiFontPlan, MissingFamilyDropsToBuiltIn) {
  const Plan p = plan({true, true, false, false, kTierLarge});
  EXPECT_EQ(p.source, Source::BuiltIn);
  expectSizes(p, 8, 10, 12);
  EXPECT_FALSE(p.showTextSizeRow);
}

TEST(UiFontPlan, FailedLoadDropsToBuiltIn) {
  const Plan p = plan({true, true, true, false, kTierLarge});
  EXPECT_EQ(p.source, Source::BuiltIn);
  expectSizes(p, 8, 10, 12);
  EXPECT_FALSE(p.showTextSizeRow);
}

TEST(UiFontPlan, BuildWithoutVectorFontsIsAlwaysBuiltIn) {
  const Plan p = plan({false, true, true, true, kTierLarge});
  EXPECT_EQ(p.source, Source::BuiltIn);
  expectSizes(p, 8, 10, 12);
  EXPECT_FALSE(p.showTextSizeRow);
}

TEST(UiFontPlan, PointSizesCompareByValue) {
  EXPECT_TRUE((PointSizes{8, 10, 12}) == (PointSizes{8, 10, 12}));
  EXPECT_TRUE((PointSizes{8, 10, 12}) != (PointSizes{8, 10, 14}));
  EXPECT_TRUE((PointSizes{7, 10, 12}) != (PointSizes{8, 10, 12}));
  EXPECT_TRUE(plan(ttf(kTierLarge)).sizes == tierSizes(kTierLarge));
}

TEST(UiFontPlan, FontRowShowsForACardFamilyOrAStoredName) {
  EXPECT_TRUE(interfaceFontRowVisible(true, true, false));
  EXPECT_TRUE(interfaceFontRowVisible(true, false, true));  // stored family missing: can reset to Built-in
  EXPECT_TRUE(interfaceFontRowVisible(true, true, true));
  EXPECT_FALSE(interfaceFontRowVisible(true, false, false));
}

TEST(UiFontPlan, FontRowHiddenWithoutVectorFonts) {
  EXPECT_FALSE(interfaceFontRowVisible(false, true, true));
  EXPECT_FALSE(interfaceFontRowVisible(false, false, true));
}
