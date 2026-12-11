#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

#include "TaskRules.h"

// The Task sections of the Today screen (Overdue, Today with Pinned, Done today) and the detail line under a row.
// Pure and host-tested; the sections use the same rules as the stat strip, so the counts match the rows.
namespace tasks {

struct LedgerSections {
  std::vector<size_t> overdue;  // indexes into the Task vector, oldest due first
  std::vector<size_t> today;    // due today, then Pinned
  std::vector<size_t> done;     // done today, newest first
};

LedgerSections ledgerSections(std::span<const Task> tasks, const DayContext& ctx);

// Translated texts for the detail line. `late`, `repeatsEvery` take one %d; a format with any other conversion falls
// back to the English text (undefined behaviour in snprintf otherwise).
enum DetailLabel : size_t {
  kLateOne,         // "1 day late"
  kLate,            // "%d days late"
  kRepeatsDaily,    // "repeats every day"
  kRepeatsEvery,    // "repeats every %d days"
  kRepeatsWeekly,   // "repeats weekly"
  kRepeatsMonthly,  // "repeats monthly"
  kPinnedDetail,    // "pinned"
  kDetailLabelCount
};
using DetailLabels = std::array<const char*, kDetailLabelCount>;

// "3 days late \xC2\xB7 repeats every 3 days \xC2\xB7 pinned". The first part is "N days late" for an open overdue
// Task, otherwise `dueText` (the caller's formatted due Day; empty for none). A done Task is never late or pinned.
std::string taskDetail(const Task& task, const DayContext& ctx, const std::string& dueText, const DetailLabels& labels);

}  // namespace tasks
