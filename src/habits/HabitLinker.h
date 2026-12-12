#pragma once

#include <cstdint>
#include <optional>

// Firmware glue (not host-built): the Linked Habit check (habits/LinkedCheck.h) with the trusted clock, the hardware
// random bits and the "set the clock" hint. Callers only report what was saved, after a successful save; the check
// decides whether to tick. It never runs on a timer or a page turn. With no Linked Habit a save reads nothing from
// the card; it writes only when a Tick is made.
namespace habitlinker {

// A Reading Session that started at `sessionStart` (UTC epoch seconds) was saved.
void onReadingSaved(int64_t sessionStart);
// A Focus Session that started at `sessionStart` ran to the end of its timer.
void onFocusCompleted(int64_t sessionStart);
// An Expense was saved on `day` (a habits Day, tasks::dayOf). `previousDay` is the Day it was on before, when it was
// edited: choosing the Day it already has ticks nothing. A new Expense, or one moved onto a new Day, ticks the Habits
// linked to Expenses; the Day's first Expense is enough.
void onExpenseSaved(int64_t day, std::optional<int64_t> previousDay = std::nullopt);

}  // namespace habitlinker
