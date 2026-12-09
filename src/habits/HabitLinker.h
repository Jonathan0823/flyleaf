#pragma once

#include <cstdint>

// Firmware glue (not host-built): the Linked Habit check. It runs only when a Reading Session or a Focus
// Session was just saved (never on a timer or a page turn), for the Day that session started in. With no
// Linked Habit it costs one small file read; it writes only when a Tick is made.
namespace habitlinker {

// A Reading Session that started at `sessionStart` (UTC epoch seconds) was saved.
void onReadingSaved(int64_t sessionStart);
// A Focus Session that started at `sessionStart` ran to the end of its timer.
void onFocusCompleted(int64_t sessionStart);
// An Expense was saved on `day` (a habits Day, tasks::dayOf): new, or moved onto that Day. Ticks the Habits linked to
// Expenses; the Day's first Expense is enough.
void onExpenseSaved(int64_t day);

}  // namespace habitlinker
