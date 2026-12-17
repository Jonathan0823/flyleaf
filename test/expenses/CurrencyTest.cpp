#include <gtest/gtest.h>

#include <algorithm>
#include <set>
#include <string>

#include "Currency.h"
#include "ExpenseRules.h"

using namespace expenses;

TEST(Currency, TheTableStartsWithIdrAndHasUniqueCodes) {
  ASSERT_GE(currencyCount(), 30u);
  EXPECT_STREQ(currencyAt(0).code, "IDR");  // the default; the table is append-only
  std::set<std::string> seen;
  for (size_t i = 0; i < currencyCount(); ++i) {
    const Currency& c = currencyAt(i);
    EXPECT_EQ(std::string(c.code).size(), 3u);
    EXPECT_TRUE(seen.insert(c.code).second) << c.code;
    EXPECT_LE(c.decimals, 2);
    EXPECT_EQ(currencyIndex(c.code), static_cast<int>(i));
  }
}

TEST(Currency, FindsByExactCode) {
  ASSERT_NE(findCurrency("USD"), nullptr);
  EXPECT_EQ(findCurrency("USD")->decimals, 2);
  EXPECT_EQ(findCurrency("usd"), nullptr);
  EXPECT_EQ(findCurrency("XYZ"), nullptr);
  EXPECT_EQ(findCurrency(""), nullptr);
  EXPECT_FALSE(isKnownCurrency("XYZ"));
  EXPECT_EQ(currencyIndex("XYZ"), -1);
  EXPECT_STREQ(currencyOrDefault("XYZ").code, "IDR");
  EXPECT_EQ(currencyDecimals("IDR"), 0);
  EXPECT_EQ(currencyDecimals("JPY"), 0);
  EXPECT_EQ(currencyDecimals("EUR"), 2);
  EXPECT_EQ(currencyDecimals("XYZ"), 0);
  EXPECT_EQ(minorPerMajor("USD"), 100);
  EXPECT_EQ(minorPerMajor("IDR"), 1);
}

TEST(Currency, CodeValidity) {
  EXPECT_TRUE(currencyCodeValid("IDR"));
  EXPECT_TRUE(currencyCodeValid("XYZ"));
  EXPECT_TRUE(currencyCodeValid("ABCDEFG"));
  EXPECT_FALSE(currencyCodeValid(""));
  EXPECT_FALSE(currencyCodeValid("ABCDEFGH"));
  EXPECT_FALSE(currencyCodeValid("U$D"));
  EXPECT_FALSE(currencyCodeValid("a b"));
  EXPECT_FALSE(currencyCodeValid("a\"b"));
}

TEST(FormatAmount, ZeroDecimalSymbolBeforeWithDotThousands) {  // IDR
  EXPECT_EQ(formatAmount(0, "IDR"), "Rp 0");
  EXPECT_EQ(formatAmount(999, "IDR"), "Rp 999");
  EXPECT_EQ(formatAmount(25000, "IDR"), "Rp 25.000");
  EXPECT_EQ(formatAmount(1'234'567, "IDR"), "Rp 1.234.567");
  EXPECT_EQ(formatAmount(999'999'999, "IDR"), "Rp 999.999.999");
  EXPECT_EQ(formatAmount(-25000, "IDR"), "-Rp 25.000");
}

TEST(FormatAmount, ZeroDecimalSymbolBeforeWithCommaThousands) {  // JPY
  EXPECT_EQ(formatAmount(1234567, "JPY"),
            "\xC2\xA5"
            "1,234,567");
  EXPECT_EQ(formatAmount(5, "JPY"),
            "\xC2\xA5"
            "5");
}

TEST(FormatAmount, TwoDecimalsSymbolBeforeDotDecimal) {  // USD
  EXPECT_EQ(formatAmount(450, "USD"), "$4.50");
  EXPECT_EQ(formatAmount(5, "USD"), "$0.05");
  EXPECT_EQ(formatAmount(0, "USD"), "$0.00");
  EXPECT_EQ(formatAmount(100, "USD"), "$1.00");
  EXPECT_EQ(formatAmount(123456789, "USD"), "$1,234,567.89");
  EXPECT_EQ(formatAmount(999'999'999, "USD"), "$9,999,999.99");
  EXPECT_EQ(formatAmount(-450, "USD"), "-$4.50");
}

TEST(FormatAmount, SymbolAfterWithCommaDecimal) {  // EUR
  EXPECT_EQ(formatAmount(450, "EUR"), "4,50 \xE2\x82\xAC");
  EXPECT_EQ(formatAmount(123456789, "EUR"), "1.234.567,89 \xE2\x82\xAC");
}

TEST(FormatAmount, SpaceThousandsAndApostropheThousands) {
  EXPECT_EQ(formatAmount(123456789, "SEK"), "1 234 567,89 kr");
  EXPECT_EQ(formatAmount(123456789, "CHF"), "CHF 1'234'567.89");
  EXPECT_EQ(formatAmount(123456789, "BRL"), "R$ 1.234.567,89");
}

TEST(FormatAmount, ZeroDecimalSymbolAfter) {  // VND
  EXPECT_EQ(formatAmount(25000, "VND"), "25.000\xE2\x82\xAB");
}

TEST(FormatAmount, UnknownCurrencyShowsItsCodeAndPlainDigits) {
  EXPECT_EQ(formatAmount(1234, "XYZ"), "XYZ 1234");
  EXPECT_EQ(formatAmount(1234567, "XYZ"), "XYZ 1234567");
  EXPECT_EQ(formatAmount(-5, "XYZ"), "-XYZ 5");
}

TEST(FormatAmount, WritesIntoAFixedBufferAndNeverOverruns) {
  char buf[32];
  const size_t n = formatAmount(std::span<char>(buf), 123456789, "USD");
  EXPECT_EQ(std::string(buf), "$1,234,567.89");
  EXPECT_EQ(n, 13u);
  char tiny[6];
  EXPECT_EQ(formatAmount(std::span<char>(tiny), 123456789, "USD"), 5u);
  EXPECT_EQ(std::string(tiny), "$1,23");
  char one[1];
  EXPECT_EQ(formatAmount(std::span<char>(one), 5, "USD"), 0u);
  EXPECT_EQ(one[0], '\0');
  EXPECT_EQ(formatAmount(std::span<char>(), 5, "USD"), 0u);
}

TEST(FormatAmount, TheLongestStringsFitTheSummaryBuffer) {
  // The Summary cards and rows keep 40 bytes (ExpensesActivity::text, ExpenseSummaryActivity::cardText).
  size_t longest = 0;
  for (size_t i = 0; i < currencyCount(); ++i) {
    longest = std::max(longest, formatAmount(-kMaxAmount, currencyAt(i).code).size());
  }
  EXPECT_LT(longest, 24u);
}

TEST(FormatAmountPartial, ShowsOnlyWhatIsTyped) {
  char buf[32];
  formatAmountPartial(std::span<char>(buf), 400, "USD", 0, false);
  EXPECT_EQ(std::string(buf), "$4");
  formatAmountPartial(std::span<char>(buf), 400, "USD", 0, true);
  EXPECT_EQ(std::string(buf), "$4.");
  formatAmountPartial(std::span<char>(buf), 450, "USD", 1, true);
  EXPECT_EQ(std::string(buf), "$4.5");
  formatAmountPartial(std::span<char>(buf), 405, "USD", 2, true);
  EXPECT_EQ(std::string(buf), "$4.05");
  formatAmountPartial(std::span<char>(buf), 450, "EUR", 0, true);
  EXPECT_EQ(std::string(buf), "4, \xE2\x82\xAC");
  formatAmountPartial(std::span<char>(buf), 25000, "IDR", 0, true);  // no decimals: no mark
  EXPECT_EQ(std::string(buf), "Rp 25.000");
}

TEST(ParseAmount, ZeroDecimalCurrencies) {
  int64_t v = 0;
  ASSERT_TRUE(parseAmount("25000", "IDR", v));
  EXPECT_EQ(v, 25000);
  ASSERT_TRUE(parseAmount("999999999", "JPY", v));
  EXPECT_EQ(v, 999'999'999);
  EXPECT_FALSE(parseAmount("1000000000", "IDR", v));
  EXPECT_FALSE(parseAmount("0", "IDR", v));
  EXPECT_FALSE(parseAmount("4.5", "IDR", v));  // no fraction in a 0-decimal currency
  EXPECT_FALSE(parseAmount("1.0", "XYZ", v));
}

TEST(ParseAmount, TwoDecimalCurrencies) {
  int64_t v = 0;
  ASSERT_TRUE(parseAmount("4.50", "USD", v));
  EXPECT_EQ(v, 450);
  ASSERT_TRUE(parseAmount("4.5", "USD", v));
  EXPECT_EQ(v, 450);
  ASSERT_TRUE(parseAmount("4", "USD", v));
  EXPECT_EQ(v, 400);
  ASSERT_TRUE(parseAmount("4.", "EUR", v));
  EXPECT_EQ(v, 400);
  ASSERT_TRUE(parseAmount(".05", "EUR", v));
  EXPECT_EQ(v, 5);
  ASSERT_TRUE(parseAmount("0.01", "USD", v));
  EXPECT_EQ(v, 1);
  ASSERT_TRUE(parseAmount("9999999.99", "USD", v));
  EXPECT_EQ(v, 999'999'999);
  EXPECT_FALSE(parseAmount("10000000.00", "USD", v));
  EXPECT_FALSE(parseAmount("4.505", "USD", v));
  EXPECT_FALSE(parseAmount("0.00", "USD", v));
  EXPECT_FALSE(parseAmount("", "USD", v));
  EXPECT_FALSE(parseAmount(".", "USD", v));
  EXPECT_FALSE(parseAmount("1.2.3", "USD", v));
  EXPECT_FALSE(parseAmount("1,50", "USD", v));
  EXPECT_FALSE(parseAmount("-4.50", "USD", v));
  EXPECT_FALSE(parseAmount("4e2", "USD", v));
  EXPECT_FALSE(parseAmount("99999999999999999999", "USD", v));
}

TEST(ParseAmount, RoundTripsWithFormat) {
  for (const char* code : {"IDR", "USD", "EUR", "JPY"}) {
    for (const int64_t amount : {int64_t{1}, int64_t{99}, int64_t{12345}, int64_t{999'999'999}}) {
      std::string text = std::to_string(amount);
      const int d = currencyDecimals(code);
      if (d > 0) {
        while (text.size() <= static_cast<size_t>(d)) text.insert(text.begin(), '0');
        text.insert(text.size() - d, ".");
      }
      int64_t v = 0;
      ASSERT_TRUE(parseAmount(text, code, v)) << code << " " << text;
      EXPECT_EQ(v, amount);
    }
  }
}

TEST(Currency, MostNegativeAmountDoesNotOverflow) {
  EXPECT_EQ(formatAmount(INT64_MIN, "IDR"), "-Rp 9.223.372.036.854.775.808");
}

TEST(Currency, JsonDescribesHowToFormat) {
  EXPECT_EQ(currencyJson("USD"),
            "{\"code\":\"USD\",\"symbol\":\"$\",\"after\":false,\"space\":false,\"thousands\":\",\",\"decimal\":\".\","
            "\"decimals\":2}");
  EXPECT_EQ(currencyJson("IDR"),
            "{\"code\":\"IDR\",\"symbol\":\"Rp\",\"after\":false,\"space\":true,\"thousands\":\".\",\"decimal\":\"\","
            "\"decimals\":0}");
  EXPECT_EQ(currencyJson("XYZ"),
            "{\"code\":\"XYZ\",\"symbol\":\"XYZ\",\"after\":false,\"space\":true,\"thousands\":\"\",\"decimal\":\"\","
            "\"decimals\":0}");
}

// A symbol the interface font cannot draw would show as a blank box, so such a currency must use its ISO code as the
// symbol. The intervals are copied from the generated interface faces (lib/EpdFont/builtinFonts/notoui_*.h, built by
// lib/EpdFont/scripts/convert-builtin-fonts.sh ui_face; fontconvert.py keeps only code points some face in the stack
// has): { 0x20, 0x7E }, { 0xA0, 0x17F } and { 0x20A0, 0x20C0 } in every one of them (e.g. notoui_10_regularIntervals).
// U+0E3F (THB), the Arabic dirham and riyal signs are not among them, so THB, AED and SAR use their codes.
TEST(Currency, EverySymbolHasAGlyphInTheInterfaceFont) {
  auto covered = [](uint32_t cp) {
    return (cp >= 0x20 && cp <= 0x7E) || (cp >= 0xA0 && cp <= 0x17F) || (cp >= 0x20A0 && cp <= 0x20C0);
  };
  for (size_t i = 0; i < currencyCount(); ++i) {
    const std::string s = currencyAt(i).symbol;
    ASSERT_FALSE(s.empty()) << currencyAt(i).code;
    for (size_t p = 0; p < s.size();) {
      const auto b = static_cast<unsigned char>(s[p]);
      uint32_t cp = b;
      size_t len = 1;
      if (b >= 0xF0) {
        cp = b & 0x07;
        len = 4;
      } else if (b >= 0xE0) {
        cp = b & 0x0F;
        len = 3;
      } else if (b >= 0xC0) {
        cp = b & 0x1F;
        len = 2;
      }
      for (size_t k = 1; k < len; ++k) cp = (cp << 6) | (static_cast<unsigned char>(s[p + k]) & 0x3F);
      EXPECT_TRUE(covered(cp)) << currencyAt(i).code << " U+" << std::hex << cp;
      p += len;
    }
  }
}
