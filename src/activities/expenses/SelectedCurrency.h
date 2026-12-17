#pragma once

#include <string_view>

#include "CrossPointSettings.h"
#include "expenses/Currency.h"

// The currency the Currency setting selects, as a table entry's code (IDR when the stored text is not in the table).
// New Expenses are saved in it and months are totalled in it.
inline std::string_view selectedCurrency() { return expenses::currencyOrDefault(SETTINGS.currency).code; }
inline int decimalsOfCurrency() { return expenses::currencyDecimals(selectedCurrency()); }
