#include "PlannerStats.h"

namespace tasks {

PlannerCounts plannerCounts(std::span<const Task> tasks, const DayContext& ctx, const LedgerSections& sections) {
  PlannerCounts out;
  out.done = static_cast<uint32_t>(sections.done.size());
  out.overdue = static_cast<uint32_t>(sections.overdue.size());
  out.total = static_cast<uint32_t>(sections.overdue.size() + sections.today.size() + sections.done.size());
  for (const size_t index : sections.overdue) {
    const int64_t late = ctx.today - tasks[index].due;
    if (late > out.oldestOverdueDays) out.oldestOverdueDays = late;
  }
  return out;
}

PlannerCounts plannerCounts(std::span<const Task> tasks, const DayContext& ctx) {
  LedgerSections sections;
  ledgerSections(tasks, ctx, sections);  // out of memory: empty sections, so zero counts
  return plannerCounts(tasks, ctx, sections);
}

DayBounds dayBoundsUtc(const DayContext& ctx) {
  const int64_t from = ctx.today * 86400 - ctx.utcOffset;
  return {from, from + 86400};
}

}  // namespace tasks
