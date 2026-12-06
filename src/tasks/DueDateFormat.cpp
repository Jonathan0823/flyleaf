#include "DueDateFormat.h"

#include <cstdio>

#include "TaskRules.h"

namespace tasks {

std::string formatDueDate(const int64_t day, const int currentYear, const DueLabels& labels) {
  int year = 0;
  int month = 1;
  int dayOfMonth = 1;
  civilOfDay(day, year, month, dayOfMonth);
  const char* weekday = labels.weekdays[weekdayOfDay(day)];
  const char* monthName = labels.months[month - 1];

  char buffer[64];
  if (currentYear != 0 && year == currentYear) {
    snprintf(buffer, sizeof(buffer), labels.format, weekday, dayOfMonth, monthName);
  } else {
    snprintf(buffer, sizeof(buffer), labels.formatWithYear, weekday, dayOfMonth, monthName, year);
  }
  return buffer;
}

}  // namespace tasks
