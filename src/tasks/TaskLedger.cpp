#include "TaskLedger.h"

#include <algorithm>
#include <cstdio>

#include "DueDateFormat.h"

namespace tasks {

namespace {

template <typename V>
bool reserveExact(V& v, const size_t count) {
  if (count == 0) return true;
  if (!records::psram::canAllocate(count * sizeof(typename V::value_type))) return false;
  v.reserve(count);
  return true;
}

}  // namespace

bool ledgerSections(std::span<const Task> tasks, const DayContext& ctx, LedgerSections& out) {
  out = LedgerSections{};
  // todayRows and recentDoneRows build their own lists first. Probe for those only as far as rows can exist: open
  // Tasks that are Pinned or due by today, and Tasks done today (a superset of both lists).
  size_t candidates = 0;
  for (const Task& t : tasks) {
    const bool onToday = !t.done && (t.pinned || (ctx.valid && t.hasDue && t.due <= ctx.today));
    const bool doneToday = ctx.valid && t.doneAt > 0 && dayOf(t.doneAt, ctx.utcOffset) == ctx.today;
    if (onToday || doneToday) ++candidates;
  }
  if (candidates > 0 && !records::psram::canAllocate(candidates * (sizeof(TodayRow) + sizeof(size_t)))) return false;
  const std::vector<TodayRow> rows = todayRows(tasks, ctx);
  const std::vector<size_t> done = recentDoneRows(tasks, ctx, 0);
  const auto overdue = static_cast<size_t>(
      std::count_if(rows.begin(), rows.end(), [](const TodayRow& r) { return r.group == Group::Overdue; }));
  if (!reserveExact(out.overdue, overdue) || !reserveExact(out.today, rows.size() - overdue) ||
      !reserveExact(out.done, done.size())) {
    out = LedgerSections{};
    return false;
  }
  for (const TodayRow& row : rows) (row.group == Group::Overdue ? out.overdue : out.today).push_back(row.index);
  out.done.assign(done.begin(), done.end());
  return true;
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
