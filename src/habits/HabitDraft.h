#pragma once

#include <cstdint>
#include <string_view>

#include "HabitList.h"

// What the on-device "Add a habit" flow asks for after the name: how the Habit gets ticked and, for a
// Linked Habit, the amount. Pure and host-tested in test/habits; TasksActivity only presents the choices.
namespace habits {

enum class LinkChoice : uint8_t { Manual, Reading, Focus, Expense };

// The slider for a linked choice's amount. Manual has no amount (all zeros).
struct AmountRange {
  uint32_t min;
  uint32_t max;
  uint32_t initial;
  int smallStep;
  int largeStep;
};

Link linkOf(LinkChoice choice);
AmountRange amountRange(LinkChoice choice);

// Adds the Habit like habits::api::create does. A Manual Habit ignores `amount`; a linked one needs it within
// amountRange (BadLink otherwise).
HabitList::Result addHabit(HabitList& list, std::string_view title, LinkChoice choice, uint32_t amount, int64_t now,
                           uint32_t random);

}  // namespace habits
