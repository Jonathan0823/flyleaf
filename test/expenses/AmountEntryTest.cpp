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

TEST(AmountEntry, UsdTakesAPointAndTwoDigits) {
  AmountEntry a("USD");
  EXPECT_EQ(a.display(), "$0");
  a.digit(4);
  EXPECT_EQ(a.display(), "$4");
  a.point();
  EXPECT_EQ(a.display(), "$4.");
  a.digit(5);
  EXPECT_EQ(a.display(), "$4.5");
  EXPECT_EQ(a.value(), 450);
  a.digit(0);
  EXPECT_EQ(a.display(), "$4.50");
  a.digit(7);  // only two digits after the point
  EXPECT_EQ(a.value(), 450);
  EXPECT_TRUE(a.canContinue());
}

TEST(AmountEntry, WholeUsdIsInCents) {
  AmountEntry a("USD");
  a.digit(1);
  a.digit(2);
  EXPECT_EQ(a.value(), 1200);
  a.thousands();
  EXPECT_EQ(a.value(), 1'200'000);
}

TEST(AmountEntry, ABareFractionIsAnAmount) {
  AmountEntry a("EUR");
  a.point();
  a.digit(0);
  a.digit(5);
  EXPECT_EQ(a.value(), 5);
  EXPECT_EQ(a.display(), "0,05 \xE2\x82\xAC");
}

TEST(AmountEntry, BackspaceUndoesDigitsThenThePointThenWholeDigits) {
  AmountEntry a("USD");
  a.digit(4);
  a.digit(2);
  a.point();
  a.digit(5);
  a.backspace();
  EXPECT_EQ(a.display(), "$42.");
  a.backspace();
  EXPECT_FALSE(a.hasPoint());
  EXPECT_EQ(a.display(), "$42");
  a.backspace();
  EXPECT_EQ(a.value(), 400);
  a.backspace();
  a.digit(4);
  a.point();
  a.digit(9);
  a.backspace();
  a.digit(1);
  EXPECT_EQ(a.value(), 410);  // 4.1: the 9 was taken back
}

TEST(AmountEntry, TheLimitIsInMinorUnits) {
  AmountEntry a("USD");
  for (int i = 0; i < 7; ++i) a.digit(9);
  EXPECT_EQ(a.value(), 999'999'900);
  a.digit(9);  // 99,999,999 dollars: too big
  EXPECT_EQ(a.value(), 999'999'900);
  a.point();
  a.digit(9);
  a.digit(9);
  EXPECT_EQ(a.value(), 999'999'999);
  a.backspace();
  a.backspace();
  a.digit(9);
  EXPECT_EQ(a.value(), 999'999'990);
}

TEST(AmountEntry, ThousandsAfterThePointIsIgnored) {
  AmountEntry a("USD");
  a.digit(1);
  a.point();
  a.thousands();
  EXPECT_EQ(a.value(), 100);
}

TEST(AmountEntry, ZeroDecimalCurrenciesIgnoreThePointAndKeepThousands) {
  for (const char* code : {"IDR", "JPY", "XYZ"}) {
    AmountEntry a(code);
    a.digit(2);
    a.point();
    a.digit(5);
    a.thousands();
    EXPECT_FALSE(a.hasPoint());
    EXPECT_EQ(a.value(), 25000) << code;
  }
  AmountEntry j("JPY");
  j.digit(1);
  j.digit(5);
  EXPECT_EQ(j.display(),
            "\xC2\xA5"
            "15");
  EXPECT_EQ(j.decimals(), 0);
}

TEST(AmountEntry, DisplayToWritesIntoABuffer) {
  AmountEntry a("USD");
  a.digit(7);
  a.point();
  char out[16];
  EXPECT_EQ(a.displayTo(out, sizeof(out)), 3u);
  EXPECT_EQ(std::string(out), "$7.");
}
