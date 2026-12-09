#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "ExpenseEntryActivity.h"
#include "activities/UiListActivity.h"
#include "components/OptionPopup.h"
#include "expenses/ExpenseLog.h"
#include "records/PsramAllocator.h"
#include "tasks/TaskRules.h"

// The Expenses screen: the month's total and today's total, then the month's Expenses newest first, grouped by Day.
// Long-press or swipe an Expense for its edit menu. Without a clock it offers nothing to add. Allows auto-sleep.
class ExpensesActivity final : public UiListActivity {
 public:
  ExpensesActivity(GfxRenderer& renderer, MappedInputManager& mappedInput);

  void onEnter() override;
  void render(RenderLock&&) override;

 private:
  enum class RowKind : uint8_t { Add, Total, Message, Expense, Earlier, Later };
  struct Row {
    RowKind kind;
    int16_t expense;  // index into month.items for RowKind::Expense
  };
  int listCount() const override { return static_cast<int>(rows.size()); }
  void buildScreen(UiScreen& screen) override;
  void activateIndex(int index) override;
  bool handleCustomInput() override;
  const char* headerTitle() const override;
  void onRowLongPress(int index) override;
#if FREEINK_CAP_TOUCH
  // Swipe an Expense left and tap the icon: the same menu as a long-press.
  bool canSwipeDelete(int index) const override;
  void swipeDelete(int index) override { onRowLongPress(index); }
  bool swipeRevealMenu(int index) const override { return canSwipeDelete(index); }
#endif

  void refreshClock();
  // Rereads the month (outside the render lock), then rebuilds the rows under it. Rows only change here.
  void reload();
  void rebuildRowsLocked();
  void showMessage(StrId message);
  void openEntry();
  void moveMonth(int delta);
  // Edit menu of an Expense. Callers pass a copy without its text (expenses::withoutText: nothing to allocate, so
  // nothing to fail) since a reload frees the row; `title` is what the menu shows.
  void showExpenseMenu(const expenses::Expense& expense, const std::string& title);
  // The note of the loaded Expense with this id, or empty.
  std::string noteOf(const expenses::Expense& expense) const;
  void editWith(const expenses::Expense& expense, const expenses::ExpenseLog::Edit& change);
  void startEntryEdit(const expenses::Expense& expense, ExpenseEntryActivity::Mode mode);
  void askNote(const expenses::Expense& expense);
  void askDelete(const expenses::Expense& expense);
  void showResult(expenses::ExpenseLog::Result result);

  expenses::ExpenseLog log;
  expenses::MonthExpenses month;
  tasks::DayContext day;
  bool loadFailed = false;
  int viewYear = 0;  // the month shown; 0 until the first load (then this month)
  int viewMonth = 0;
  bool viewingNow = true;
  OptionPopup optionPopup;

  // `items` point into `texts` and `month`: rebuilt together under the render lock, sized before they are filled.
  std::vector<Row, records::PsramAllocator<Row>> rows;
  std::vector<records::PsramString, records::PsramAllocator<records::PsramString>> texts;  // label, then heading
  std::vector<freeink::ui::ListItem, records::PsramAllocator<freeink::ui::ListItem>> items;
  std::string monthTotalText;
  std::string monthName;
  std::string todayTotalText;
};
