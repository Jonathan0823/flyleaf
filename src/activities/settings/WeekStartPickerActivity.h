#pragma once

#include "activities/UiListActivity.h"
#include "calendar/WeekStart.h"

// Week-start selection list (Monday, Sunday, Saturday). Selecting an entry stores it in SETTINGS.weekStart, saves,
// and returns. Back is reported as a cancel so first-run setup can tell it from a pick. Used by first-run setup
// only; Settings keeps its inline "Week starts on" row.
class WeekStartPickerActivity final : public UiListActivity {
 public:
  explicit WeekStartPickerActivity(GfxRenderer& renderer, MappedInputManager& mappedInput);

  void onEnter() override;

 private:
  int listCount() const override;
  void buildScreen(UiScreen& screen) override;
  void activateIndex(int index) override;
  void onBackButton() override;
  const char* headerTitle() const override;

  freeink::ui::ListItem rowItems_[calendar::kWeekStartCount]{};
};
