#include "TaskLedger.h"

#include <cstdio>

#include "DueDateFormat.h"

namespace tasks {

LedgerSections ledgerSections(std::span<const Task> tasks, const DayContext& ctx) {
  LedgerSections out;
  for (const TodayRow& row : todayRows(tasks, ctx)) {
    (row.group == Group::Overdue ? out.overdue : out.today).push_back(row.index);
  }
  out.done = recentDoneRows(tasks, ctx, 0);
  return out;
}

namespace {

std::string formatCount(const char* format, const char* fallback, int value) {
  const char* use = (format != nullptr && formatTakes(format, "d")) ? format : fallback;
  char text[96];
  snprintf(text, sizeof(text), use, value);
  return text;
}

void append(std::string& out, const std::string& part) {
  if (part.empty()) return;
  if (!out.empty()) out += " \xC2\xB7 ";
  out += part;
}

}  // namespace

std::string taskDetail(const Task& task, const DayContext& ctx, const std::string& dueText,
                       const DetailLabels& labels) {
  std::string out;
  const bool open = !task.done && !tickedToday(task, ctx);
  if (open && ctx.valid && task.hasDue && task.due < ctx.today) {
    const int64_t late = ctx.today - task.due;
    append(out, late == 1 ? std::string(labels[kLateOne])
                          : formatCount(labels[kLate], "%d days late", static_cast<int>(late)));
  } else if (task.hasDue) {
    append(out, dueText);
  }
  switch (task.rep.kind) {
    case RepeatRule::Kind::Every:
      append(out, task.rep.every == 1 ? std::string(labels[kRepeatsDaily])
                                      : formatCount(labels[kRepeatsEvery], "repeats every %d days", task.rep.every));
      break;
    case RepeatRule::Kind::Weekdays:
      append(out, labels[kRepeatsWeekly]);
      break;
    case RepeatRule::Kind::MonthDay:
      append(out, labels[kRepeatsMonthly]);
      break;
    case RepeatRule::Kind::None:
      break;
  }
  if (task.pinned && !task.done) append(out, labels[kPinnedDetail]);
  return out;
}

}  // namespace tasks
