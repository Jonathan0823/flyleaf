#include "HabitWeek.h"

#include <algorithm>
#include <cstring>

namespace habits {

WeekStrip weekStrip(const TickedFn& ticked, const int64_t today) {
  WeekStrip strip;
  for (int back = kWeekDays - 1; back >= 0; --back) {
    strip.ticked[kWeekDays - 1 - back] = ticked(today - back);
  }
  strip.streak = currentStreak(ticked, today);
  return strip;
}

void leftToday(const std::span<const std::string_view> titles, const std::span<const bool> tickedToday,
               const std::span<char> out) {
  if (out.empty()) return;
  constexpr std::string_view kEllipsis = "\xE2\x80\xA6";
  const size_t limit = out.size() - 1;  // room for the NUL
  size_t used = 0;
  bool cut = false;
  const auto put = [&](const std::string_view s) {
    const size_t n = std::min(s.size(), limit - used);
    std::memcpy(out.data() + used, s.data(), n);
    used += n;
    if (n < s.size()) cut = true;
  };
  bool any = false;
  for (size_t i = 0; i < titles.size() && i < tickedToday.size() && !cut; ++i) {
    if (tickedToday[i]) continue;
    if (any) put(", ");
    put(titles[i]);
    any = true;
  }
  if (cut && limit >= kEllipsis.size()) {
    used = std::min(used, limit - kEllipsis.size());
    // out[used] is the first byte dropped: back off while it continues a UTF-8 character.
    while (used > 0 && (static_cast<unsigned char>(out[used]) & 0xC0) == 0x80) --used;
    std::memcpy(out.data() + used, kEllipsis.data(), kEllipsis.size());
    used += kEllipsis.size();
  }
  out[used] = '\0';
}

}  // namespace habits
