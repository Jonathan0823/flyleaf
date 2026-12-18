#pragma once

#include <FreeInkUI.h>

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "CrossPointSettings.h"
#include "activities/Activity.h"
#include "components/OptionPopup.h"
#include "components/UiAppHost.h"
#include "expenses/AmountEntry.h"
#include "expenses/CategoryList.h"
#include "expenses/ExpenseLog.h"
#include "expenses/ExpensePaging.h"

// Adding an Expense in about three taps: amount on a number pad (with 000), Next, then a Category on the 3x4 grid,
// which saves it for now. In Add mode "More" sets a note (through the note picker, with Type... and, when one is set,
// Clear note) and a Day first. EditAmount / EditCategory reuse the pad / grid for an existing Expense. A bottom row has
// "More" (Add mode) and "+ Add": a new Category from the keyboard, saved with the Expense (an existing name is used as
// spelled). The Category stays if the save fails. A long-press on a tile (or holding Confirm on it) opens Rename /
// Remove (Other is locked); neither saves the Expense. The footer buttons ignore long-press: it acts as a tap. With
// more than 12 Categories the grid is paged 12 a page: a row
// "< 1/2 >" sits above the footer (tap, or swipe left / right on touch); with buttons, moving past the last tile of a
// page goes on to the next and wraps round. `initialDay` (Add mode) starts on that absolute Day (see
// tasks::dayOfCivil), as if chosen under "More"; kept as a Day, so a save after midnight stays on it or is refused.
// In Add mode, a tap on a Category that has notes on this month's or last month's Expenses (counted from Today, read
// once on entry; a failed read means none) and no note set under More opens the Note step (NotePickerActivity): one
// tap on a note saves with it, "Save without note" saves without, "Type..." saves with what is typed; Back returns to
// the grid. Back from the grid returns to the pad; Back from the pad closes. Allows auto-sleep.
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
  static constexpr freeink::ui::ActionId ACTION_ADD_CATEGORY = 5;
  static constexpr freeink::ui::ActionId ACTION_PAGE = 6;
  static constexpr int kPadKeys = 12;       // 1-9, 000, 0, delete
  static constexpr int kTilesPerPage = 12;  // the 3x4 grid; the tile storage is one page
  static constexpr int kKeyThousands = 100;
  static constexpr int kKeyDelete = 101;
  static constexpr int kKeyPoint = 102;        // the decimal point, in place of "000" for a currency with decimals
  static constexpr int kNextIndex = kPadKeys;  // the Next button follows the keys in the highlight order

  const char* padLabel(int index) const;
  int padValue(int index) const;
  void seedEntry();  // types the edited Expense's amount into the pad

  static void screenTrampoline(UiScreen& screen, void* user);
  static void onKeyEvent(const freeink::ui::ActionEvent& event, void* user);
  static void onNextEvent(const freeink::ui::ActionEvent& event, void* user);
  static void onCategoryEvent(const freeink::ui::ActionEvent& event, void* user);
  static void onMoreEvent(const freeink::ui::ActionEvent& event, void* user);
  static void onAddCategoryEvent(const freeink::ui::ActionEvent& event, void* user);
  static void onPageEvent(const freeink::ui::ActionEvent& event, void* user);

  void buildScreen(UiScreen& screen);
  void drawReadout();
  int stepCount() const;  // highlight stops on the current step
  void moveHighlight(int delta);
  int tileCount() const;
  expenses::ExpensePage categoryPage() const;
  void followHighlight();  // under the render lock: the page shows the highlighted tile
  bool turnPage(int delta, bool wrap);
  void activateHighlight();
  void pressKey(int value);
  void goNext();
  void goBack();
  void pickCategory(int index);
  void saveWithCategory(std::string_view category, const std::string& note);
  void openNoteStep(std::string category, const expenses::RecentNotes& notes);
  void addCategory();
  void onCategoryNamed(const std::string& text);
  void openCategoryMenu(int index);
  void askRename(const std::string& id, const std::string& name);
  void onRenamed(const std::string& id, const std::string& oldName, const std::string& text);
  void askRemove(const std::string& id, const std::string& name, int index);
  void afterCategoryEdit();
  void removeCategory(const std::string& id, int index);
  static StrId messageFor(expenses::CategoryList::Result result);
  void showCategoryResult(expenses::CategoryList::Result result);
  void showMessage(StrId message);
  void finishWith(expenses::ExpenseLog::Result result);
  void openMore();
  void askNote();
  bool showsMore() const { return mode == Mode::Add && step == Step::Category; }
  int moreIndex() const { return static_cast<int>(categories.names().size()); }
  // "+ Add" follows "More" (Add mode) or the tiles (EditCategory mode) in the highlight order.
  int addIndex() const { return moreIndex() + (showsMore() ? 1 : 0); }

  Mode mode;
  expenses::Expense editing;
  std::string pendingNote;
  std::string noteCategory;  // the Category the Note step saves to
  std::optional<int64_t> pendingDay;
  Step step = Step::Amount;
  expenses::AmountEntry entry;
  expenses::CategoryList categories;
  expenses::ExpenseLog log;
  expenses::MonthExpenses::List recentExpenses;  // this and last month's, for the Note step; empty when unread
  int highlight = 0;
  int pageFirst = 0;  // index of the first tile of the page shown on the Category step
  // On touch boards the highlight is hidden until a button press and hidden again by a tap, so touch users never see
  // a black tile they did not choose. Always shown on boards without touch.
  bool highlightShown = true;
  bool categoriesLoaded = false;
  OptionPopup optionPopup;
  freeink::ui::FooterAction footerActions[2];  // the Category step's bottom row
  freeink::ui::FooterAction pageActions[3];    // "<", "1/2", ">" above it when there is more than one page
  char pageLabel[16] = {};
  // TileGridProps embeds a StyleSet, so keep it (and the items) off the render stack.
  freeink::ui::TileGridProps gridProps;
  freeink::ui::TileGridItem gridItems[kTilesPerPage];
};
