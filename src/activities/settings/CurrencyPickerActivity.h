#pragma once
#include <vector>

#include "activities/UiListActivity.h"

// Currency selection list (src/expenses/Currency.cpp table). Selecting an entry stores its ISO code in
// SETTINGS.currency, saves, and returns.
class CurrencyPickerActivity final : public UiListActivity {
 public:
  explicit CurrencyPickerActivity(GfxRenderer& renderer, MappedInputManager& mappedInput);

  void onEnter() override;

 private:
  int listCount() const override;
  void buildScreen(UiScreen& screen) override;
  void activateIndex(int index) override;
  const char* headerTitle() const override;

  std::vector<freeink::ui::ListItem> rowItems_;
};
