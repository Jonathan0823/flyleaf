#pragma once

#include <BoardConfig.h>

#include <cstdint>
#include <optional>
#include <string>

#include "ExpenseEntryActivity.h"
#include "activities/Activity.h"
#include "calendar/MonthCalendar.h"
#include "components/OptionPopup.h"
#include "expenses/ExpenseCalendar.h"
#include "expenses/ExpenseLog.h"
#include "tasks/TaskRules.h"

// The Expenses screen (#100): a month calendar whose Days are shaded by their spend, the month's and today's
// totals, and the list of only the selected Day's Expenses. Tap a Day, or Day - / Day + (they cross into the
// neighbouring month), to pick the Day; tap an Expense (or Open) for its edit menu. The month arrows move the
// month (never past this one) and select Day 1, or Today in the current month. The grid and its hit-testing are
// the shared calendar::MonthCalendar (#99); the per-Day totals, shading and Day rules are expenses/ExpenseCalendar.
//
// Battery: nothing runs on a timer. The month's file is read when the screen opens, when the month changes and
// after an edit (outside the render lock); a tap redraws once. The Day is re-checked before each tap or button.
// Without a clock it offers nothing to add. Allows auto-sleep.
class ExpensesActivity final : public Activity {
 public:
  ExpensesActivity(GfxRenderer& renderer, MappedInputManager& mappedInput);

  bool allowsLongIdleSleep() const override { return true; }
  void onEnter() override;
  void loop() override;
  void render(RenderLock&&) override;

 private:
  struct Layout {
    bool sideBySide = false;  // Desk (480 high): the calendar left, the totals, buttons and Day list right
    int left = 0;             // content left edge
    int width = 0;
    int navLeft = 0;  // month row
    int navWidth = 0;
    int navY = 0;
    int navH = 0;
    int arrowW = 0;
    int totalsX = 0;  // Month / Today totals
    int totalsW = 0;
    int totalsY = 0;
    int totalsH = 0;
    int todayX = 0;
    int addX = 0;  // the Add button
    int addY = 0;
    int addW = 0;
    int addH = 0;
    int summaryX = 0;  // the Summary link (a button when side by side)
    int summaryY = 0;
    int summaryW = 0;
    int summaryH = 0;
    int weekdayY = 0;
    int weekdayH = 0;
    int legendX = 0;  // less / more legend
    int legendY = 0;
    int legendH = 0;
    int listX = 0;  // the Day list column
    int listW = 0;
    int ruleY = 0;  // line above the Day list
    int headingY = 0;
    int headingH = 0;
    int listY = 0;  // first Expense row
    int rowH = 0;
    int listBottom = 0;
  };

  Layout layout();  // also places the shared calendar grid
  void refreshClock();
  // True when the Day changed since the screen was drawn: it reloads and redraws, and the caller drops its input.
  bool dayRolledOver();
  // Rereads the month (outside the render lock), then swaps it in under the lock.
  void reload();
  void showMessage(StrId message);
  void openEntry();
  void onAdd();
  void openSummary();  // the Summary of the month shown
  void moveMonth(int delta);
  void goToDay(int64_t day);  // reloads when the Day is in another month
  void handleTap(int x, int y);

  // The Expenses of the selected Day are the ones of `month` with that Day, in its order (newest first).
  int dayCount() const;
  const expenses::Expense* nthOfDay(int n) const;
  int visibleRows(const Layout& l, int count) const;
  int firstVisible(const Layout& l, int count) const;
  void moveRow(int delta);  // button focus: Add, Summary, then the Day's Expenses
  void openRow(int n);
  // Index (in the Day's list) of the Expense row drawn at (x, y), or -1.
  int rowAt(const Layout& l, int x, int y) const;
  int revealWidth(const Layout& l) const;  // the "..." button a left swipe shows at the end of a row
  void closeReveal();
#if FREEINK_CAP_TOUCH
  // Touch gestures on the Day's Expenses: a long-press opens the edit menu; a left swipe reveals a button that
  // opens the same menu (its Delete asks first). True when the pass is used up.
  bool handleTouchGestures();
#endif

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
  expenses::MonthExpenses month;  // what the screen draws: changed only under the render lock
  expenses::MonthSpend spend;     // per-Day totals of `month`, fixed storage
  calendar::MonthCalendar cal;    // the shown month (year() == 0 until the first load)
  tasks::DayContext day;
  bool loadFailed = false;
  int viewYear = 0;  // the month shown; 0 until the first load (then this month)
  int viewMonth = 0;
  int64_t selectedDay = 0;
  int rowSel = -1;       // highlighted Expense of the Day (button navigation), -1 = none
  int focusAction = 0;   // highlighted button instead of a row: 0 none, 1 Add, 2 Summary
  int firstRow = 0;      // first Expense of the Day shown
  int revealedRow = -1;  // Expense of the Day whose swipe button is showing, -1 = none (changed under the render lock)
  OptionPopup optionPopup;
};
