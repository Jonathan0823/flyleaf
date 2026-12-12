#pragma once

#include <cstdint>
#include <optional>

#include "TaskList.h"

namespace tasks {

// What the owner is told after a Task was ticked (Home, Tasks and Pomodoro all use this; each shows it its own way).
struct TickNotice {
  enum class Kind {
    None,        // nothing to say: a plain Task ticked, or the Task no longer exists
    NextDue,     // a recurring Task rolled forward: show its next due date (dueDay)
    SetClock,    // a recurring Task needs the clock
    Newer,       // the Tasks file was written by newer firmware
    Limit,       // the open-Task limit
    SaveFailed,  // the Tasks file could not be read or written
    NoMemory,    // out of memory: the list must be opened again; the change may already be saved
  };
  Kind kind = Kind::None;
  int64_t dueDay = 0;  // only for NextDue
};

// `rolledDue` is the out value of TaskList::tick, set only when a recurring Task rolled forward.
TickNotice tickNotice(TaskList::Result result, const std::optional<int64_t>& rolledDue);

}  // namespace tasks
