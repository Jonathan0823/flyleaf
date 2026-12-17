#pragma once

#include <cstdint>
#include <string>
#include <string_view>

#include "Currency.h"

// The amount typed on the number pad (digits 0-9, a "000" key, a decimal point key and backspace) in one currency.
// A key that would pass the 999,999,999 limit (in minor units) is ignored. A currency with decimals takes a point and
// that many digits after it; one without (IDR, JPY) ignores the point. Pure: the pad only presents it.
namespace expenses {

class AmountEntry {
 public:
  // `currency` is an ISO code; one not in the table is typed as whole numbers.
  explicit AmountEntry(std::string_view currency = kDefaultCurrency);

  void digit(int d);
  void thousands();  // the "000" key: three zeros on the whole part, only before the point
  void point();      // the decimal point key; ignored when the currency has no decimals or one is already typed
  void backspace();  // the last digit, else the point, else nothing
  int decimals() const { return decimals_; }
  bool hasPoint() const { return point_; }
  // The amount in minor units: 4.5 typed in USD is 450.
  int64_t value() const;
  bool canContinue() const { return value() >= 1; }
  // What is typed, formatted for the currency: "Rp 25.000", "$4", "$4.", "$4.5" (not padded to "$4.50" while typing).
  std::string display() const;
  // Same into a fixed buffer (no allocation). Returns the length.
  size_t displayTo(char* out, size_t size) const;

 private:
  bool fits(int64_t whole, int64_t fraction, int fractionDigits) const;
  char currency_[kMaxCurrencyChars + 1] = {};
  int decimals_ = 0;
  int64_t whole_ = 0;     // major units typed so far
  int64_t fraction_ = 0;  // the digits typed after the point, as an integer
  int fractionDigits_ = 0;
  bool point_ = false;
};

}  // namespace expenses
