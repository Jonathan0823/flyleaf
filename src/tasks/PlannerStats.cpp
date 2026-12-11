#include "PlannerStats.h"

namespace tasks {

PlannerCounts plannerCounts(std::span<const Task> tasks, const DayContext& ctx) {
  PlannerCounts out;
  const auto today = todayRows(tasks, ctx);
  const auto done = recentDoneRows(tasks, ctx, 0);
  out.done = static_cast<uint32_t>(done.size());
  out.total = static_cast<uint32_t>(today.size() + done.size());
  for (const TodayRow& row : today) {
    if (row.group != Group::Overdue) continue;
    ++out.overdue;
    const Task& t = tasks[row.index];
    const int64_t late = ctx.today - t.due;
    if (late > out.oldestOverdueDays) out.oldestOverdueDays = late;
  }
  return out;
}

void dayBoundsUtc(const DayContext& ctx, int64_t& from, int64_t& to) {
  from = ctx.today * 86400 - ctx.utcOffset;
  to = from + 86400;
}

}  // namespace tasks
