#include "HabitStreak.h"

#include <algorithm>

#include "tasks/TaskRules.h"

namespace habits {

uint32_t currentStreak(const TickedFn& ticked, int64_t today) {
  int64_t day = today;
  if (!ticked(day)) day = today - 1;  // today is still pending
  uint32_t n = 0;
  while (n < static_cast<uint32_t>(kMaxStreakScan) && ticked(day)) {
    ++n;
    --day;
  }
  return n;
}

uint32_t runThrough(const TickedFn& ticked, int64_t day, int64_t today) {
  if (day > today || !ticked(day)) return 0;
  uint32_t n = 1;
  for (int64_t d = day - 1; n < static_cast<uint32_t>(kMaxStreakScan) && ticked(d); --d) ++n;
  for (int64_t d = day + 1; d <= today && n < static_cast<uint32_t>(kMaxStreakScan) && ticked(d); ++d) ++n;
  return n;
}

uint32_t scanBest(const TickedFn& ticked, int64_t from, int64_t to) {
  uint32_t best = 0;
  uint32_t run = 0;
  for (int64_t d = from; d <= to; ++d) {
    run = ticked(d) ? run + 1 : 0;
    best = std::max(best, run);
  }
  return best;
}

uint32_t bestAfterTick(uint32_t storedBest, const TickedFn& ticked, int64_t day, int64_t today) {
  return std::max(storedBest, runThrough(ticked, day, today));
}

uint32_t bestAfterRemoval(uint32_t storedBest, uint32_t runBefore, const TickedFn& ticked, int64_t start,
                          int64_t today) {
  if (runBefore < storedBest) return storedBest;  // the best run is somewhere else and untouched
  return scanBest(ticked, start, today);
}

MonthGrid monthGrid(int year, int month) {
  MonthGrid g;
  g.year = year;
  g.month = month;
  g.length = tasks::monthLength(year, month);
  g.firstDay = tasks::dayOfCivil(year, month, 1);
  g.firstColumn = tasks::weekdayOfDay(g.firstDay);
  return g;
}

void shiftMonth(int& year, int& month, int delta) {
  int index = year * 12 + (month - 1) + delta;
  year = index / 12;
  month = index % 12 + 1;
}

}  // namespace habits
