#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "activities/UiListActivity.h"
#include "components/OptionPopup.h"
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
  enum class RowKind : uint8_t { Add, Total, Message, Expense };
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

  void refreshClock();
  // Rereads the shown month (outside the render lock) and rebuilds the rows under it.
  void reload();
  void rebuildRowsLocked();
  void showMessage(StrId message);
  void openEntry();

  expenses::ExpenseLog log;
  expenses::MonthExpenses month;
  tasks::DayContext day;
  bool loadFailed = false;
  OptionPopup optionPopup;

  // Row storage: the items point into these strings and into `month`, so all of it is rebuilt together under the
  // render lock, with the vectors sized (probed) before the items are filled.
  std::vector<Row, records::PsramAllocator<Row>> rows;
  std::vector<records::PsramString, records::PsramAllocator<records::PsramString>> texts;  // label, then heading
  std::vector<freeink::ui::ListItem, records::PsramAllocator<freeink::ui::ListItem>> items;
  std::string monthTotalText;
  std::string todayTotalText;
};
