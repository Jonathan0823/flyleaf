#pragma once

#include <cstdint>
#include <span>

#include "TaskLedger.h"
#include "TaskRules.h"

// The numbers on the Today screen's Planner header. Pure and host-tested in test/tasks; they use the same sections as
// the rows (ledgerSections), so the strip always matches the list.
namespace tasks {

struct PlannerCounts {
  uint32_t done = 0;   // Tasks done today (recentDoneRows with 0 days)
  uint32_t total = 0;  // the Today list (Overdue, Today, Pinned) plus the ones done today
  uint32_t overdue = 0;
  int64_t oldestOverdueDays = 0;  // days since the oldest overdue due date; 0 when nothing is overdue
};

// Counts from sections the caller already built (the Today screen builds them once per rebuild).
PlannerCounts plannerCounts(std::span<const Task> tasks, const DayContext& ctx, const LedgerSections& sections);
PlannerCounts plannerCounts(std::span<const Task> tasks, const DayContext& ctx);

// The UTC epoch range [from, to) of the Day in `ctx` (local midnight to the next one), for the reading-minutes query.
struct DayBounds {
  int64_t from = 0;
  int64_t to = 0;
};
DayBounds dayBoundsUtc(const DayContext& ctx);

}  // namespace tasks
