#include "ClockText.h"

#include <cstdio>

#include "tasks/DueDateFormat.h"

namespace clocktext {

bool formatDeskDate(char* buf, const size_t size, const char* format, const char* formatWithYear, const int day,
                    const char* monthName, const int year) {
  if (buf == nullptr || size == 0) return false;
  if (monthName == nullptr) monthName = "";
  int written = 0;
  if (year > 0) {
    const char* use = tasks::formatTakes(formatWithYear, "dsd") ? formatWithYear : "%d %s %d";
    written = snprintf(buf, size, use, day, monthName, year);
  } else {
    const char* use = tasks::formatTakes(format, "ds") ? format : "%d %s";
    written = snprintf(buf, size, use, day, monthName);
  }
  return written >= 0 && static_cast<size_t>(written) < size;
}

bool format12Hour(char* buf, const size_t size, const int hour, const int minute, const char* suffix) {
  if (buf == nullptr || size == 0) return false;
  if (suffix == nullptr) suffix = "";
  int hour12 = hour % 12;
  if (hour12 == 0) hour12 = 12;
  // Measure first so a too-small buffer is refused rather than cut.
  const int needed = snprintf(nullptr, 0, "%d:%02d %s", hour12, minute, suffix);
  if (needed < 0 || static_cast<size_t>(needed) >= size) {
    buf[0] = '\0';
    return false;
  }
  snprintf(buf, size, "%d:%02d %s", hour12, minute, suffix);
  return true;
}

}  // namespace clocktext
