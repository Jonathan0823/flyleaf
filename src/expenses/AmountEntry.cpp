#include "AmountEntry.h"

#include "ExpenseRules.h"

namespace expenses {

bool AmountEntry::append(int64_t factor, int64_t add) {
  const int64_t next = amount * factor + add;
  if (next > kMaxAmount) return false;
  amount = next;
  return true;
}

void AmountEntry::digit(int d) {
  if (d >= 0 && d <= 9) append(10, d);
}

void AmountEntry::thousands() { append(1000, 0); }

void AmountEntry::backspace() { amount /= 10; }

std::string AmountEntry::display() const { return formatRupiah(amount); }

}  // namespace expenses
