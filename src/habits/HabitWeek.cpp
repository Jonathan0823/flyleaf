#include "HabitWeek.h"

namespace habits {

WeekStrip weekStrip(const TickedFn& ticked, const int64_t today) {
  WeekStrip strip;
  for (int back = kWeekDays - 1; back >= 0; --back) {
    strip.ticked[kWeekDays - 1 - back] = ticked(today - back);
  }
  strip.streak = currentStreak(ticked, today);
  return strip;
}

std::string leftToday(const std::span<const std::string_view> titles, const std::span<const bool> tickedToday) {
  std::string out;
  for (size_t i = 0; i < titles.size() && i < tickedToday.size(); ++i) {
    if (tickedToday[i]) continue;
    if (!out.empty()) out += ", ";
    out.append(titles[i].data(), titles[i].size());
  }
  return out;
}

}  // namespace habits
