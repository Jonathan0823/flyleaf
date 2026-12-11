#pragma once

#include <cstdint>
#include <span>
#include <string>
#include <vector>

#include "TaskRules.h"

// The Task sections of the Today screen's Planner page (#159; GLOSSARY.md: Today, Overdue, Pinned, Day): Overdue,
// Today (Pinned included) and Done today, each with its rows in order, plus the detail line under a row. Pure: no
// firmware headers, host-tested in test/tasks. The sections come from the same rules as the stat strip
// (todayRows, recentDoneRows), so the counts always match the rows.
namespace tasks {

struct LedgerSections {
  std::vector<size_t> overdue;  // indexes into the Task vector, oldest due first
  std::vector<size_t> today;    // due today, then Pinned
  std::vector<size_t> done;     // done today, newest first
};

LedgerSections ledgerSections(std::span<const Task> tasks, const DayContext& ctx);

// Translated texts for the detail line. `late`, `repeatsEvery` take one %d; a format with any other conversion falls
// back to the English text (undefined behaviour in snprintf otherwise).
struct DetailLabels {
  const char* lateOne;       // "1 day late"
  const char* late;          // "%d days late"
  const char* repeatsDaily;  // "repeats every day"
  const char* repeatsEvery;  // "repeats every %d days"
  const char* repeatsWeekly;
  const char* repeatsMonthly;
  const char* pinned;
};

// "3 days late \xC2\xB7 repeats every 3 days \xC2\xB7 pinned". The first part is "N days late" for an open overdue
// Task, otherwise `dueText` (the caller's formatted due Day; empty for none). A done Task is never late or pinned.
std::string taskDetail(const Task& task, const DayContext& ctx, const std::string& dueText, const DetailLabels& labels);

}  // namespace tasks
