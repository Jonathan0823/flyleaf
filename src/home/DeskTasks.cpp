#include "DeskTasks.h"

#include <I18n.h>
#include <Logging.h>

#include <algorithm>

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

bool DeskTasks::tick(const int slot) {
  if (slot < 0 || slot >= shown) return false;
  const std::string id = rows[slot].id;  // copied: the rows are picked again below
  refreshDay();
  const bool ok = list.setDone(id, true, day.now) == tasks::TaskList::Result::Ok;
  if (!ok) LOG_ERR("HOME", "Could not tick the Task");
  pick();
  return ok;
}

void DeskTasks::pick() {
  const auto today = tasks::todayRows(list.tasks(), day);
  RenderLock lock;  // the render task reads the rows; building them first keeps the locked part short
  shown = 0;
  for (const auto& entry : today) {
    if (shown >= kMax) break;
    const tasks::Task& task = list.tasks()[entry.index];
    Row& row = rows[shown++];
    row.id.assign(task.id.data(), task.id.size());
    row.title.assign(task.title.data(), titleBytes(task.title));
    row.overdue = entry.group == tasks::Group::Overdue;
    if (task.hasDue) {
      row.due = taskDueText(task.due, day);
    } else {
      row.due = task.pinned ? tr(STR_TASKS_PINNED) : "";
    }
  }
}
