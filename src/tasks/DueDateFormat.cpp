#include "DueDateFormat.h"

#include <cstdio>

#include "TaskRules.h"

namespace tasks {

bool formatTakes(const char* format, const char* expected) {
  if (format == nullptr || expected == nullptr) return false;
  for (const char* p = format; *p != '\0'; ++p) {
    if (*p != '%') continue;
    ++p;
    if (*p == '%') continue;
    if ((*p != 's' && *p != 'd') || *p != *expected) return false;
    ++expected;
  }
  return *expected == '\0';
}

std::string formatDueDate(const int64_t day, const int currentYear, const DueLabels& labels) {
  int year = 0;
  int month = 1;
  int dayOfMonth = 1;
  civilOfDay(day, year, month, dayOfMonth);
  const char* weekday = labels.weekdays[weekdayOfDay(day)];
  const char* monthName = labels.months[month - 1];

  char buffer[64];
  if (currentYear != 0 && year == currentYear) {
    const char* format = formatTakes(labels.format, "sds") ? labels.format : "%s %d %s";
    snprintf(buffer, sizeof(buffer), format, weekday, dayOfMonth, monthName);
  } else {
    const char* format = formatTakes(labels.formatWithYear, "sdsd") ? labels.formatWithYear : "%s %d %s %d";
    snprintf(buffer, sizeof(buffer), format, weekday, dayOfMonth, monthName, year);
  }
  return buffer;
}

}  // namespace tasks
