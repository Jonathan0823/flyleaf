#pragma once

#include <FreeInkUI.h>
#include <I18n.h>

#include <cstdint>
#include <functional>

#include "activities/Activity.h"
#include "components/OptionPopup.h"

// Choosing the Day of an Expense (#90): Today / Yesterday / Pick a Day (a slider of days back, up to a year). The
// callback gets how many days before today were chosen (0, 1 or more); the caller turns that into a Day and the
// ExpenseLog refuses a Day out of range. Back from the picker chooses nothing.
void askExpenseDay(Activity& host, GfxRenderer& renderer, MappedInputManager& mappedInput, OptionPopup& popup,
                   std::function<void(uint32_t daysBack)> onChosen);

// Shared by the Expenses screens: the content margin below the header and above the button hints, inside the safe
// area, and an OK-only message popup (the popup copies the text).
freeink::ui::Insets expenseContentInsets(GfxRenderer& renderer);
void showExpenseMessage(OptionPopup& popup, StrId message);
