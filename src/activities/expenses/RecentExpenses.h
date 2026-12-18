#pragma once

#include "expenses/ExpenseLog.h"

// This month's and last month's Expenses (counted from Today), for the note picker's past notes: shared by the entry
// screen (Add mode) and the Day list's Note edit. Reads the card, so call it outside the render lock. Finishes a
// pending month move first. A failed read, an unset clock or PSRAM running out leaves `out` empty and returns false:
// the picker then shows no past notes, and saving is never blocked.
bool loadRecentExpenses(expenses::ExpenseLog& log, expenses::MonthExpenses::List& out);
