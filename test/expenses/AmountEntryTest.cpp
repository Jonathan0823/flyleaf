#include <gtest/gtest.h>

#include "AmountEntry.h"

using namespace expenses;

TEST(AmountEntry, ShowsRupiahAsYouType) {
  AmountEntry a;
  EXPECT_EQ(a.display(), "Rp 0");
  EXPECT_FALSE(a.canContinue());
  a.digit(2);
  a.digit(5);
  a.thousands();
  EXPECT_EQ(a.value(), 25000);
  EXPECT_EQ(a.display(), "Rp 25.000");
  EXPECT_TRUE(a.canContinue());
}

TEST(AmountEntry, BackspaceDropsTheLastDigit) {
  AmountEntry a;
  a.digit(1);
  a.digit(2);
  a.backspace();
  EXPECT_EQ(a.value(), 1);
  a.backspace();
  a.backspace();
  EXPECT_EQ(a.value(), 0);
}

TEST(AmountEntry, IgnoresKeysThatWouldPass999999999) {
  AmountEntry a;
  for (int i = 0; i < 9; ++i) a.digit(9);
  EXPECT_EQ(a.value(), 999'999'999);
  a.digit(1);
  a.thousands();
  EXPECT_EQ(a.value(), 999'999'999);
  AmountEntry b;
  b.digit(1);
  for (int i = 0; i < 3; ++i) b.thousands();  // 1 000 000 000: too big, the last 000 is ignored
  EXPECT_EQ(b.value(), 1'000'000);
}

TEST(AmountEntry, LeadingZeroesAndAZeroThousandsStayZero) {
  AmountEntry a;
  a.digit(0);
  a.thousands();
  EXPECT_EQ(a.value(), 0);
  EXPECT_FALSE(a.canContinue());
  a.digit(7);
  EXPECT_EQ(a.value(), 7);
}
