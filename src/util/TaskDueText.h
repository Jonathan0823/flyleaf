#pragma once

#include <cstdint>
#include <string>

#include "tasks/TaskRules.h"
#include "tasks/TaskTickNotice.h"

// A Task's due Day as the device shows it ("Fri 4 Dec", "Fri 4 Dec 2027" outside the current year), in the
// user's language. Thin firmware wrapper: the rule lives in tasks::formatDueDate (host-tested).
std::string taskDueText(int64_t dueDay, const tasks::DayContext& today);
// "Next: Fri 4 Dec": the line shown after a recurring Task rolled forward to `dueDay`.
std::string taskNextDueText(int64_t dueDay, const tasks::DayContext& today);
// The words for a tick's notice (tasks::tickNotice): the next due date or the reason it failed; empty for None.
std::string taskTickNoticeText(const tasks::TickNotice& notice, const tasks::DayContext& today);
