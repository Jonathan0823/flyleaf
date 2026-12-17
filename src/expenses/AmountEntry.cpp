#include "AmountEntry.h"

#include <cstring>

#include "ExpenseRules.h"

namespace expenses {

AmountEntry::AmountEntry(const std::string_view currency) {
  const std::string_view code = currencyCodeValid(currency) ? currency : std::string_view(kDefaultCurrency);
  std::memcpy(currency_, code.data(), code.size());
  currency_[code.size()] = '\0';
  decimals_ = currencyDecimals(currency_);
}

bool AmountEntry::fits(const int64_t whole, const int64_t fraction, const int fractionDigits) const {
  int64_t scale = 1;
  for (int i = 0; i < decimals_; ++i) scale *= 10;
  int64_t fractionMinor = fraction;
  for (int i = fractionDigits; i < decimals_; ++i) fractionMinor *= 10;
  if (whole > kMaxAmount) return false;  // also keeps whole * scale from overflowing
  return whole * scale + fractionMinor <= kMaxAmount;
}

void AmountEntry::digit(const int d) {
  if (d < 0 || d > 9) return;
  if (point_) {
    if (fractionDigits_ >= decimals_) return;
    const int64_t next = fraction_ * 10 + d;
    if (!fits(whole_, next, fractionDigits_ + 1)) return;
    fraction_ = next;
    ++fractionDigits_;
    return;
  }
  const int64_t next = whole_ * 10 + d;
  if (fits(next, 0, 0)) whole_ = next;
}

void AmountEntry::thousands() {
  if (point_) return;
  const int64_t next = whole_ * 1000;
  if (fits(next, 0, 0)) whole_ = next;
}

void AmountEntry::point() {
  if (decimals_ > 0) point_ = true;
}

void AmountEntry::backspace() {
  if (fractionDigits_ > 0) {
    fraction_ /= 10;
    --fractionDigits_;
  } else if (point_) {
    point_ = false;
  } else {
    whole_ /= 10;
  }
}

int64_t AmountEntry::value() const {
  int64_t minor = whole_;
  for (int i = 0; i < decimals_; ++i) minor *= 10;
  int64_t fractionMinor = fraction_;
  for (int i = fractionDigits_; i < decimals_; ++i) fractionMinor *= 10;
  return minor + fractionMinor;
}

size_t AmountEntry::displayTo(char* out, const size_t size) const {
  return formatAmountPartial(std::span<char>(out, size), value(), currency_, fractionDigits_, point_);
}

std::string AmountEntry::display() const {
  char text[48];
  const size_t n = displayTo(text, sizeof(text));
  return std::string(text, n);
}

}  // namespace expenses
