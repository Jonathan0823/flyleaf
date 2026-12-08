#include "DeskTasks.h"

#include <I18n.h>
#include <Logging.h>

#include <algorithm>
#include <cstdio>

#include "activities/RenderLock.h"
#include "focus/FocusService.h"
#include "records/SdRecordIo.h"
#include "util/LocalUtcOffset.h"
#include "util/TaskDueText.h"

namespace {
// The column is 250 px wide: a title longer than this never shows, so only this much is copied (on a UTF-8 boundary).
constexpr size_t kMaxTitleBytes = 96;

size_t titleBytes(const records::PsramString& title) {
  size_t n = std::min(title.size(), kMaxTitleBytes);
  while (n > 0 && n < title.size() && (static_cast<uint8_t>(title[n]) & 0xC0) == 0x80) --n;
  return n;
}
}  // namespace

std::string DeskTasks::noticeText(const tasks::TaskList::Result result, const int64_t rolledDue) const {
  if (result == tasks::TaskList::Result::NoClock) return tr(STR_TASKS_SET_CLOCK_FIRST);
  if (result != tasks::TaskList::Result::Ok || rolledDue == INT64_MIN) return "";
  char text[64];
  snprintf(text, sizeof(text), tr(STR_TASKS_NEXT_DUE), taskDueText(rolledDue, day).c_str());
  return text;
}

std::string DeskTasks::takeNotice() {
  std::string out;
  out.swap(notice);
  return out;
}

DeskTasks::DeskTasks() : list(records::SdRecordIo::instance()) {}

void DeskTasks::refreshDay() {
  const int64_t now = FocusService::now();  // the trusted clock, 0 until it is set
  day = tasks::makeDayContext(now, localUtcOffsetSeconds(now));
}

void DeskTasks::load() {
  refreshDay();
  if (!list.load()) LOG_ERR("HOME", "Could not read the Tasks file");
  pick();
}

bool DeskTasks::dayChanged() const {
  const int64_t now = FocusService::now();
  return tasks::dayChanged(day, tasks::makeDayContext(now, localUtcOffsetSeconds(now)));
}

DeskTasks::TickResult DeskTasks::tick(const int slot) {
  {
    RenderLock lock;
    if (!drawnCurrent || slot < 0 || slot >= shown) return TickResult::Ignored;
  }
  const std::string id = rows[slot].id;  // copied: the rows are picked again below
  refreshDay();
  int64_t rolledDue = INT64_MIN;  // tick() sets it only when a recurring Task rolled forward
  const auto result = list.tick(id, day, &rolledDue);
  const bool ok = result == tasks::TaskList::Result::Ok;
  const std::string text = noticeText(result, rolledDue);
  if (!ok && result != tasks::TaskList::Result::NoClock) LOG_ERR("HOME", "Could not tick the Task");
  pick();
  {
    RenderLock lock;
    notice = text;
  }
  if (result == tasks::TaskList::Result::NoClock) return TickResult::Ignored;  // nothing failed: the notice says why
  return ok ? TickResult::Ticked : TickResult::Failed;
}

void DeskTasks::pick() {
  const auto today = tasks::todayRows(list.tasks(), day);
  RenderLock lock;  // the render task reads the rows; building them first keeps the locked part short
  shown = 0;
  drawnCurrent = false;
  for (const auto& entry : today) {
    if (shown >= kMax) break;
    const tasks::Task& task = list.tasks()[entry.index];
    Row& out = rows[shown++];
    out.id.assign(task.id.data(), task.id.size());
    out.title.assign(task.title.data(), titleBytes(task.title));
    out.overdue = entry.group == tasks::Group::Overdue;
    if (task.hasDue) {
      out.due = taskDueText(task.due, day);
    } else {
      out.due = task.pinned ? tr(STR_TASKS_PINNED) : "";
    }
  }
}
