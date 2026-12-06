#pragma once

#include <cstdint>
#include <string>

// How a Task's due Day reads on the device: "Fri 4 Dec", plus the year ("Fri 4 Dec 2027") when it is not the
// current year. Pure: the caller hands in the translated names, so this module has no I/O or firmware headers
// and is host-tested in test/tasks.
namespace tasks {

struct DueLabels {
  const char* weekdays[7];  // short names, Monday first (the order of weekdayOfDay())
  const char* months[12];   // short names, January first
  // printf formats: weekday, day, month (and year). Translators order the words.
  const char* format;          // e.g. "%s %d %s"
  const char* formatWithYear;  // e.g. "%s %d %s %d"
};

// `day` is a Day (days since 1970-01-01). `currentYear` is the current local year, or 0 when the clock is unset:
// the year is then kept, since "4 Dec" alone could mean any year.
std::string formatDueDate(int64_t day, int currentYear, const DueLabels& labels);

}  // namespace tasks
