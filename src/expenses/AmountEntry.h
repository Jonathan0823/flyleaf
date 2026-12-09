#pragma once

#include <cstdint>
#include <string>

// The amount typed on the number pad (digits 0-9, a "000" key and backspace). A key that would pass the
// 999,999,999 limit is ignored. Pure: the pad only presents it.
namespace expenses {

class AmountEntry {
 public:
  void digit(int d);
  void thousands();  // the "000" key
  void backspace();
  int64_t value() const { return amount; }
  bool canContinue() const { return amount >= 1; }
  std::string display() const;  // "Rp 25.000"

 private:
  bool append(int64_t factor, int64_t add);
  int64_t amount = 0;
};

}  // namespace expenses
