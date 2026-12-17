#pragma once

#include <cstdint>

#include "activities/UiListActivity.h"

// "Choose days..." in a Task's Repeat menu: one checkbox row per weekday (in the order of the week-start setting), then
// Done. Done returns the chosen days as IntervalResult::value, a weekday mask (bit 0 = Monday); Back cancels. Done with
// no day chosen does nothing.
class WeekdayPickerActivity final : public UiListActivity {
 public:
  WeekdayPickerActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, uint8_t initialMask);

  void onEnter() override;

  // The name of a weekday, 0 = Monday.
  static const char* dayName(int mondayFirst);

 private:
  static constexpr int kDays = 7;
  static constexpr int kDoneRow = kDays;

  int listCount() const override { return kDays + 1; }
  void buildScreen(UiScreen& screen) override;
  void activateIndex(int index) override;
  void onBackButton() override;
  const char* headerTitle() const override;

  freeink::ui::ListItem rowItems[kDays + 1]{};
  uint8_t mask;
  int first;  // the weekday (Monday = 0) that opens the week; rows are in this order, the mask is not
};
