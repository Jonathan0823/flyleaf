#pragma once

#include <I18n.h>

#include <cstdio>
#include <string_view>

#include "CrossPointSettings.h"
#include "expenses/Currency.h"

// The currency the Currency setting selects, as a table entry's code (IDR when the stored text is not in the table).
// New Expenses are saved in it and months are totalled in it.
inline std::string_view selectedCurrency() { return expenses::currencyOrDefault(SETTINGS.currency).code; }
inline int decimalsOfCurrency() { return expenses::currencyDecimals(selectedCurrency()); }

// "+3 in other currencies": the note beside a total that leaves some Expenses out (see STR_EXPENSES_OTHER_CURRENCIES).
inline void formatOtherCurrencies(char* out, size_t size, int count) {
  snprintf(out, size, tr(STR_EXPENSES_OTHER_CURRENCIES), count);
}
