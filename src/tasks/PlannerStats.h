#pragma once

#include <cstdint>
#include <span>

#include "TaskRules.h"

// The numbers on the Today screen's Planner header (#157; GLOSSARY.md: Today, Overdue, Day). Pure: no firmware
// headers, host-tested in test/tasks. They come from the same rules the list uses (todayRows, recentDoneRows), so
// the strip always matches the rows under it.
namespace tasks {

struct PlannerCounts {
  uint32_t done = 0;   // Tasks done today (recentDoneRows with 0 days)
  uint32_t total = 0;  // the Today list (Overdue, Today, Pinned) plus the ones done today
  uint32_t overdue = 0;
  int64_t oldestOverdueDays = 0;  // days since the oldest overdue due date; 0 when nothing is overdue
};

PlannerCounts plannerCounts(std::span<const Task> tasks, const DayContext& ctx);

// The UTC epoch range [from, to) of the Day in `ctx` (local midnight to the next one), for the reading-minutes query.
void dayBoundsUtc(const DayContext& ctx, int64_t& from, int64_t& to);

}  // namespace tasks
