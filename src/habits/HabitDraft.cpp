#include "HabitDraft.h"

namespace habits {

Link linkOf(const LinkChoice choice) {
  switch (choice) {
    case LinkChoice::Reading:
      return Link::Reading;
    case LinkChoice::Focus:
      return Link::Focus;
    case LinkChoice::Expense:
      return Link::Expense;
    case LinkChoice::Manual:
      break;
  }
  return Link::None;
}

AmountRange amountRange(const LinkChoice choice) {
  switch (choice) {
    case LinkChoice::Reading:
      return {1, kMaxReadMinutes, 20, 1, 10};
    case LinkChoice::Focus:
      return {1, kMaxFocusSessions, 2, 1, 5};
    case LinkChoice::Expense:
      return {kExpenseLinkAmount, kExpenseLinkAmount, kExpenseLinkAmount, 1, 1};  // fixed: no picker
    case LinkChoice::Manual:
      break;
  }
  return {0, 0, 0, 1, 1};
}

HabitList::Result addHabit(HabitList& list, const std::string_view title, const LinkChoice choice,
                           const uint32_t amount, const int64_t now, const uint32_t random) {
  const Link link = linkOf(choice);
  return list.add(title, link, link == Link::None ? 0 : amount, now, random);
}

}  // namespace habits
