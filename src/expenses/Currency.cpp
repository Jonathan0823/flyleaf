#include "Currency.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

#include "ExpenseRules.h"

namespace expenses {

namespace {

// Symbols are drawn with the interface font (Latin-1 and Latin Extended-A, U+20A0-20C0 currency signs). THB, AED and
// SAR have no glyph there, so they show their ISO code. Append only: never reorder or remove.
constexpr Currency kCurrencies[] = {
    {"IDR", "Rp", false, true, '.', ',', 0},
    {"USD", "$", false, false, ',', '.', 2},
    {"EUR", "\xE2\x82\xAC", true, true, '.', ',', 2},  // euro sign, after: 1.234,50 EUR
    {"GBP", "\xC2\xA3", false, false, ',', '.', 2},    // pound sign
    {"JPY", "\xC2\xA5", false, false, ',', '.', 0},    // yen sign
    {"CNY", "CN\xC2\xA5", false, false, ',', '.', 2},
    {"KRW", "\xE2\x82\xA9", false, false, ',', '.', 0},  // won sign
    {"INR", "\xE2\x82\xB9", false, false, ',', '.', 2},  // rupee sign
    {"SGD", "S$", false, false, ',', '.', 2},
    {"MYR", "RM", false, true, ',', '.', 2},
    {"THB", "THB", false, true, ',', '.', 2},
    {"VND", "\xE2\x82\xAB", true, false, '.', ',', 0},   // dong sign, after
    {"PHP", "\xE2\x82\xB1", false, false, ',', '.', 2},  // peso sign
    {"AUD", "A$", false, false, ',', '.', 2},
    {"NZD", "NZ$", false, false, ',', '.', 2},
    {"CAD", "C$", false, false, ',', '.', 2},
    {"CHF", "CHF", false, true, '\'', '.', 2},
    {"SEK", "kr", true, true, ' ', ',', 2},
    {"NOK", "kr", true, true, ' ', ',', 2},
    {"DKK", "kr", true, true, '.', ',', 2},
    {"PLN", "z\xC5\x82", true, true, ' ', ',', 2},  // zloty (l with stroke)
    {"CZK", "K\xC4\x8D", true, true, ' ', ',', 2},  // koruna (c with caron)
    {"BRL", "R$", false, true, '.', ',', 2},
    {"MXN", "MX$", false, false, ',', '.', 2},
    {"ZAR", "R", false, true, ' ', '.', 2},
    {"TRY", "\xE2\x82\xBA", false, false, '.', ',', 2},  // lira sign
    {"AED", "AED", false, true, ',', '.', 2},
    {"SAR", "SAR", false, true, ',', '.', 2},
    {"HKD", "HK$", false, false, ',', '.', 2},
    {"TWD", "NT$", false, false, ',', '.', 2},
};
constexpr size_t kCount = sizeof(kCurrencies) / sizeof(kCurrencies[0]);

int64_t pow10(int n) {
  int64_t v = 1;
  while (n-- > 0) v *= 10;
  return v;
}

// A small cursor over a fixed buffer: writes never pass the end, the NUL always fits.
struct Out {
  char* buf;
  size_t cap;
  size_t len = 0;
  void put(char c) {
    if (cap > 0 && len + 1 < cap) buf[len++] = c;
  }
  void put(std::string_view s) {
    for (char c : s) put(c);
  }
  size_t finish() {
    if (cap > 0) buf[len] = '\0';
    return len;
  }
};

// The digits of the whole part with the thousands separator, then the fraction.
void putNumber(Out& out, int64_t amount, const Currency* cur, int decimals, int fractionShown, bool mark) {
  // Negate in unsigned arithmetic: -INT64_MIN overflows a signed value.
  const uint64_t magnitude = amount < 0 ? 0 - static_cast<uint64_t>(amount) : static_cast<uint64_t>(amount);
  const uint64_t scale = static_cast<uint64_t>(pow10(decimals));
  const uint64_t whole = magnitude / scale;
  const uint64_t fraction = magnitude % scale;
  char digits[24];
  const int n = snprintf(digits, sizeof(digits), "%llu", static_cast<unsigned long long>(whole));
  const char sep = cur ? cur->thousands : '\0';
  for (int i = 0; i < n; ++i) {
    if (sep != '\0' && i > 0 && (n - i) % 3 == 0) out.put(sep);
    out.put(digits[i]);
  }
  if (decimals <= 0) return;
  if (fractionShown > 0 || mark) out.put(cur ? cur->decimal : '.');
  if (fractionShown > 0) {
    char frac[8];
    snprintf(frac, sizeof(frac), "%0*llu", decimals, static_cast<unsigned long long>(fraction));
    for (int i = 0; i < fractionShown && i < decimals; ++i) out.put(frac[i]);
  }
}

}  // namespace

size_t currencyCount() { return kCount; }

const Currency& currencyAt(const size_t index) { return kCurrencies[index < kCount ? index : 0]; }

const Currency* findCurrency(const std::string_view code) {
  const auto it = std::find_if(std::begin(kCurrencies), std::end(kCurrencies),
                               [code](const Currency& c) { return code == c.code; });
  return it == std::end(kCurrencies) ? nullptr : &*it;
}

const Currency& currencyOrDefault(const std::string_view code) {
  const Currency* c = findCurrency(code);
  return c ? *c : kCurrencies[0];
}

int currencyIndex(const std::string_view code) {
  const Currency* c = findCurrency(code);
  return c ? static_cast<int>(c - kCurrencies) : -1;
}

int currencyDecimals(const std::string_view code) {
  const Currency* c = findCurrency(code);
  return c ? c->decimals : 0;
}

int64_t minorPerMajor(const std::string_view code) { return pow10(currencyDecimals(code)); }

bool currencyCodeValid(const std::string_view code) {
  if (code.empty() || code.size() > kMaxCurrencyChars) return false;
  return std::all_of(code.begin(), code.end(), [](const char c) {
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9');
  });
}

size_t formatAmountPartial(const std::span<char> buffer, const int64_t amount, const std::string_view code,
                           const int fractionShown, const bool mark) {
  Out out{buffer.data(), buffer.size()};
  const Currency* cur = findCurrency(code);
  if (amount < 0) out.put('-');
  if (!cur) {  // unknown: "XYZ 1234"
    out.put(code);
    out.put(' ');
    putNumber(out, amount, nullptr, 0, 0, false);
    return out.finish();
  }
  const bool after = cur->symbolAfter;
  if (!after) {
    out.put(cur->symbol);
    if (cur->symbolSpace) out.put(' ');
  }
  putNumber(out, amount, cur, cur->decimals, fractionShown, mark);
  if (after) {
    if (cur->symbolSpace) out.put(' ');
    out.put(cur->symbol);
  }
  return out.finish();
}

size_t formatAmount(const std::span<char> out, const int64_t amount, const std::string_view code) {
  const int decimals = currencyDecimals(code);
  return formatAmountPartial(out, amount, code, decimals, true);
}

std::string formatAmount(const int64_t amount, const std::string_view code) {
  char text[48];
  const size_t n = formatAmount(std::span<char>(text), amount, code);
  return std::string(text, n);
}

bool parseAmount(const std::string_view text, const std::string_view code, int64_t& minor) {
  const int decimals = currencyDecimals(code);
  int64_t whole = 0, fraction = 0;
  int wholeDigits = 0, fractionDigits = 0;
  bool point = false;
  for (const char c : text) {
    if (c == '.') {
      if (point) return false;
      point = true;
    } else if (c >= '0' && c <= '9') {
      if (!point) {
        if (++wholeDigits > 10) return false;
        whole = whole * 10 + (c - '0');
      } else {
        if (++fractionDigits > decimals) return false;
        fraction = fraction * 10 + (c - '0');
      }
    } else {
      return false;
    }
  }
  if (wholeDigits + fractionDigits == 0) return false;
  fraction *= pow10(decimals - fractionDigits);
  const int64_t value = whole * pow10(decimals) + fraction;
  if (!amountValid(value)) return false;
  minor = value;
  return true;
}

std::string currencyJson(const std::string_view code) {
  const Currency* c = findCurrency(code);
  std::string out = "{\"code\":\"";
  out.append(code);
  out += "\",\"symbol\":\"";
  if (c) {
    out += c->symbol;
  } else {
    out.append(code);
  }
  out += "\",\"after\":";
  out += c && c->symbolAfter ? "true" : "false";
  out += ",\"space\":";
  out += !c || c->symbolSpace ? "true" : "false";
  out += ",\"thousands\":\"";
  if (c && c->thousands) out += c->thousands;
  out += "\",\"decimal\":\"";
  if (c && c->decimals > 0) out += c->decimal;
  out += "\",\"decimals\":";
  out += std::to_string(c ? c->decimals : 0);
  out += '}';
  return out;
}

}  // namespace expenses
