#include "HabitCalendarView.h"

#include "tasks/TaskRules.h"

namespace habits {

MonthStats monthStats(const int year, const int month, const int64_t today, const TickedFn& ticked) {
  MonthStats s;
  const int64_t first = tasks::dayOfCivil(year, month, 1);
  const int64_t last = first + tasks::monthLength(year, month) - 1;
  const int64_t end = last < today ? last : today;
  for (int64_t d = first; d <= end; ++d) {
    ++s.daysSoFar;
    if (ticked(d)) ++s.ticked;
  }
  return s;
}

MonthArrow neighbourMonth(const int year, const int month, const int delta, const int todayYear,
                          const int todayMonth) {
  const int index = year * 12 + (month - 1) + delta;
  MonthArrow a;
  a.year = index / 12;
  a.month = index % 12 + 1;
  a.future = index > todayYear * 12 + (todayMonth - 1);
  return a;
}

void shortMonthName(const char* name, char* out, const size_t outSize) {
  if (outSize == 0) return;
  size_t n = 0;
  int letters = 0;
  while (name != nullptr && name[n] != '\0' && letters < 3) {
    ++n;  // the lead byte, then its continuation bytes (10xxxxxx)
    while ((static_cast<unsigned char>(name[n]) & 0xC0) == 0x80) ++n;
    ++letters;
  }
  if (n >= outSize) {
    n = outSize - 1;
    while (n > 0 && (static_cast<unsigned char>(name[n]) & 0xC0) == 0x80) --n;  // don't leave half a letter
  }
  for (size_t i = 0; i < n; ++i) out[i] = name[i];
  out[n] = '\0';
}

}  // namespace habits
