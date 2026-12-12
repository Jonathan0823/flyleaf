#include "TaskTickNotice.h"

namespace tasks {

TickNotice tickNotice(const TaskList::Result result, const std::optional<int64_t>& rolledDue) {
  using Kind = TickNotice::Kind;
  switch (result) {
    case TaskList::Result::Ok:
      if (rolledDue) return {Kind::NextDue, *rolledDue};
      return {};
    case TaskList::Result::BadTitle:
    case TaskList::Result::NotFound:
      return {};
    case TaskList::Result::CapReached:
      return {Kind::Limit, 0};
    case TaskList::Result::NoClock:
      return {Kind::SetClock, 0};
    case TaskList::Result::NewerSchema:
      return {Kind::Newer, 0};
    case TaskList::Result::TooLarge:
    case TaskList::Result::DueOutOfRange:
    case TaskList::Result::IoError:
      return {Kind::SaveFailed, 0};
    case TaskList::Result::OutOfMemory:
      return {Kind::NoMemory, 0};
  }
  return {};
}

}  // namespace tasks
