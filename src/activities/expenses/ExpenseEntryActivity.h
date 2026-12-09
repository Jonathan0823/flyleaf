#pragma once

#include <FreeInkUI.h>

#include <optional>
#include <string>

#include "CrossPointSettings.h"
#include "activities/Activity.h"
#include "components/OptionPopup.h"
#include "components/UiAppHost.h"
#include "expenses/AmountEntry.h"
#include "expenses/CategoryList.h"
#include "expenses/ExpenseLog.h"

// Adding an Expense in about three taps: amount on a number pad (with 000), Next, then a Category on the 3x4 grid,
// which saves it for now. In Add mode "More" sets a note and a Day first. EditAmount / EditCategory reuse the pad /
// grid for an existing Expense. `initialDay` (Add mode) starts on that absolute Day (see tasks::dayOfCivil), as if
// chosen under "More"; it is kept as a Day, so a save after midnight still lands on it or is refused as out of range.
// Back from the grid returns to the pad; Back from the pad closes. Allows auto-sleep.
class ExpenseEntryActivity final : public Activity, private UiAppHost {
 public:
  enum class Mode : uint8_t { Add, EditAmount, EditCategory };
  ExpenseEntryActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, Mode mode = Mode::Add,
                       const expenses::Expense* editing = nullptr, std::optional<int64_t> initialDay = std::nullopt);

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
  static constexpr freeink::ui::ActionId ACTION_MORE = 4;
  static constexpr int kPadKeys = 12;  // 1-9, 000, 0, delete
  static constexpr int kKeyThousands = 100;
  static constexpr int kKeyDelete = 101;
  static constexpr int kNextIndex = kPadKeys;  // the Next button follows the keys in the highlight order

  static void screenTrampoline(UiScreen& screen, void* user);
  static void onKeyEvent(const freeink::ui::ActionEvent& event, void* user);
  static void onNextEvent(const freeink::ui::ActionEvent& event, void* user);
  static void onCategoryEvent(const freeink::ui::ActionEvent& event, void* user);
  static void onMoreEvent(const freeink::ui::ActionEvent& event, void* user);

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
  void finishWith(expenses::ExpenseLog::Result result);
  void openMore();
  void askNote();
  bool showsMore() const { return mode == Mode::Add && step == Step::Category; }
  int moreIndex() const { return static_cast<int>(categories.names().size()); }

  Mode mode;
  expenses::Expense editing;
  std::string pendingNote;
  std::optional<int64_t> pendingDay;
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
