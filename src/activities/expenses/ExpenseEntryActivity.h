#pragma once

#include <FreeInkUI.h>

#include "CrossPointSettings.h"
#include "activities/Activity.h"
#include "components/OptionPopup.h"
#include "components/UiAppHost.h"
#include "expenses/AmountEntry.h"
#include "expenses/CategoryList.h"
#include "expenses/ExpenseLog.h"

// Adding an Expense in about three taps (#89): type the amount on a number pad (with a 000 key), press Next, then
// tap a Category on the 3x4 grid. That tap saves the Expense with the Day and time "now". Back from the grid goes
// back to the pad; Back from the pad closes without saving. The rules live in src/expenses (host-tested); this
// class only presents them. Buttons move a highlight over the pad / grid, Confirm presses it. The screen allows
// auto-sleep (no timers).
class ExpenseEntryActivity final : public Activity, private UiAppHost {
 public:
  ExpenseEntryActivity(GfxRenderer& renderer, MappedInputManager& mappedInput);

  bool allowsLongIdleSleep() const override { return true; }
  void closeTouchRouting() override { closeRouting(); }
  void onEnter() override;
  void loop() override;
  void render(RenderLock&&) override;

 private:
  enum class Step : uint8_t { Amount, Category };
  static constexpr freeink::ui::ActionId ACTION_KEY = 1;
  static constexpr freeink::ui::ActionId ACTION_NEXT = 2;
  static constexpr freeink::ui::ActionId ACTION_CATEGORY = 3;
  static constexpr int kPadKeys = 12;  // 1-9, 000, 0, delete
  static constexpr int kKeyThousands = 100;
  static constexpr int kKeyDelete = 101;
  static constexpr int kNextIndex = kPadKeys;  // the Next button follows the keys in the highlight order

  static void screenTrampoline(UiScreen& screen, void* user);
  static void onKeyEvent(const freeink::ui::ActionEvent& event, void* user);
  static void onNextEvent(const freeink::ui::ActionEvent& event, void* user);
  static void onCategoryEvent(const freeink::ui::ActionEvent& event, void* user);

  void buildScreen(UiScreen& screen);
  void drawReadout();
  int stepCount() const;  // highlight stops on the current step
  void moveHighlight(int delta);
  void activateHighlight();
  void pressKey(int value);
  void goNext();
  void goBack();
  void pickCategory(int index);
  void showMessage(StrId message);

  Step step = Step::Amount;
  expenses::AmountEntry entry;
  expenses::CategoryList categories;
  expenses::ExpenseLog log;
  int highlight = 0;
  bool categoriesLoaded = false;
  OptionPopup optionPopup;
  // TileGridProps embeds a StyleSet, so keep it (and the items) off the render stack.
  freeink::ui::TileGridProps gridProps;
  freeink::ui::TileGridItem gridItems[expenses::kMaxCategories > kPadKeys ? expenses::kMaxCategories : kPadKeys];
};
