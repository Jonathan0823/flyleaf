#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "activities/UiListActivity.h"
#include "components/OptionPopup.h"
#include "ExpenseEntryActivity.h"
#include "expenses/ExpenseLog.h"
#include "records/PsramAllocator.h"
#include "tasks/TaskRules.h"

// The Expenses screen (#89): this month's total and today's total, then the month's Expenses newest first,
// grouped by Day. "Add an expense" opens the number pad and the Category grid (ExpenseEntryActivity). With the
// clock unset it says "Set the clock first" and offers nothing to add. The rules live in src/expenses
// (host-tested); this class only presents them. The screen allows auto-sleep (no preventAutoSleep override).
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
  // The most Expenses listed; the rest of a very long month stays on the card.
  static constexpr size_t kMaxRows = 300;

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
  // Rereads the shown month (outside the render lock) and rebuilds the rows under it.
  void reload();
  void rebuildRowsLocked();
  void showMessage(StrId message);
  void openEntry();
  void moveMonth(int delta);
  // The Amount / Category / Note / Day / Delete menu of an Expense (#90). Copies it first: a reload frees the row.
  void showExpenseMenu(const expenses::Expense& expense);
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

  // Row storage: the items point into these strings and into `month`, so all of it is rebuilt together under the
  // render lock, with the vectors sized (probed) before the items are filled.
  std::vector<Row, records::PsramAllocator<Row>> rows;
  std::vector<records::PsramString, records::PsramAllocator<records::PsramString>> texts;  // label, then heading
  std::vector<freeink::ui::ListItem, records::PsramAllocator<freeink::ui::ListItem>> items;
  std::string monthTotalText;
  std::string monthName;
  std::string todayTotalText;
};
