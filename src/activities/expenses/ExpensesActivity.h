#pragma once

#include <BoardConfig.h>
#include <FreeInkUI.h>

#include <cstdint>
#include <optional>
#include <string>

#include "ExpenseEntryActivity.h"
#include "activities/Activity.h"
#include "calendar/MonthCalendar.h"
#include "components/OptionPopup.h"
#include "components/UiAppHost.h"
#include "expenses/ExpenseCalendar.h"
#include "expenses/ExpenseLog.h"
#include "expenses/ExpensePaging.h"
#include "tasks/TaskRules.h"

// The Expenses screen (#100): a month calendar whose Days are shaded by their spend, the month's and today's
// totals, and the list of only the selected Day's Expenses. Tap a Day, or Day - / Day + (they cross into the
// neighbouring month), to pick the Day; tap an Expense (or Open) for its edit menu. The month arrows move the
// month (never past this one) and select Day 1, or Today in the current month. The grid and its hit-testing are
// the shared calendar::MonthCalendar (#99); the per-Day totals, shading and Day rules are expenses/ExpenseCalendar.
//
// Touch goes through the shared interaction table (UiAppHost): the month arrows, Add, Summary, the calendar grid
// (one control; the tapped Day comes from calendar::MonthCalendar::dayAt) and each Day row are published as hit
// controls from buildScreen(). Long-press on a row and the left-swipe reveal are the Expenses-only extras.
//
// Battery: nothing runs on a timer. The month's file is read when the screen opens, when the month changes and
// after an edit (outside the render lock); a tap redraws once. The Day is re-checked before each tap or button.
// Without a clock it offers nothing to add. Allows auto-sleep.
class ExpensesActivity final : public Activity, private UiAppHost {
 public:
  ExpensesActivity(GfxRenderer& renderer, MappedInputManager& mappedInput);

  bool allowsLongIdleSleep() const override { return true; }
  void closeTouchRouting() override { closeRouting(); }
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
    int pagingH = 0;         // the "+N more" / position line under the rows
    bool collapsed = false;  // the calendar shows only the selected Day's week (never side by side)
    int toggleX = 0;         // the collapse / expand arrow at the end of the Day heading (stacked only)
    int toggleY = 0;         // its touch target: taller than the heading, reaching up to toggleAbove
    int toggleW = 0;
    int toggleH = 0;
    int toggleAbove = 0;
  };

  static constexpr freeink::ui::ActionId ACTION_MONTH = 1;  // value -1 / +1: the month arrows
  static constexpr freeink::ui::ActionId ACTION_ADD = 2;
  static constexpr freeink::ui::ActionId ACTION_SUMMARY = 3;
  static constexpr freeink::ui::ActionId ACTION_GRID = 4;       // the whole calendar grid
  static constexpr freeink::ui::ActionId ACTION_ROW = 5;        // value: index in the Day's list
  static constexpr freeink::ui::ActionId ACTION_MORE_ROWS = 6;  // the "+N more" line
  static constexpr freeink::ui::ActionId ACTION_REVEAL = 7;     // value: the row whose swipe button shows
  static constexpr freeink::ui::ActionId ACTION_TOGGLE = 8;     // the heading arrow: collapse or expand the calendar
  static constexpr freeink::ui::ActionId ACTION_COLLAPSE = 9;   // the "+N more" line of the full calendar

  static void screenTrampoline(UiScreen& screen, void* user);
  void buildScreen(UiScreen& screen);  // draws the screen and publishes its hit controls
  void onTouch(const freeink::ui::ActionEvent& event, const freeink::ui::InputSnapshot& snap);

  // Writes the shared calendar grid: call it under the render lock (render() holds it).
  Layout layout();
  void refreshClock();
  // True when the Day changed since the screen was drawn: it reloads and redraws, and the caller drops its input.
  bool dayRolledOver();
  // Rereads the month (outside the render lock), then publishes it with the month, Day and texts under the lock.
  // A target year / month / Day (targetYear != 0) is shown only once its data is loaded.
  void reload(int targetYear = 0, int targetMonth = 0, int64_t targetDay = 0);
  // Formats the totals, the calendar amounts and the heading of the loaded month / selected Day. Caller holds the
  // render lock; render() then draws these buffers and allocates nothing.
  void refreshTexts();
  void showMessage(StrId message);
  void openEntry();
  void onAdd();
  void openSummary();  // the Summary of the month shown
  void moveMonth(int delta);
  void goToDay(int64_t day);  // reloads when the Day is in another month

  // The Expenses of the selected Day are the ones of `month` with that Day, in its order (newest first).
  int dayCount() const;
  const expenses::Expense* nthOfDay(int n) const;
  // Expense rows per page (all of them when they fit; else the paging line takes pagingH of the room).
  int rowsPerPage(const Layout& l, int count) const;
  // The page of the Day's list shown (expenses::pageAt over firstRow). Caller holds the render lock.
  expenses::ExpensePage page(const Layout& l, int count) const;
  // Shows the page after / before the current one (swipe: no wrap; the position line: wraps). False when the list
  // is not paged. Caller holds the render lock.
  bool turnPage(int delta, bool wrap);
  // Collapses the calendar to the selected Day's week (or expands it) when the layout is stacked: one redraw, no
  // card read. False, with nothing changed, when already so or when the list is beside the calendar.
  bool setWeekCollapsed(bool on);
  void moveRow(int delta);  // button focus: Add, Summary, then the Day's Expenses
  void openRow(int n);
  // Index (in the Day's list) of the Expense row drawn at (x, y), or -1. Caller holds the render lock.
  int rowAt(const Layout& l, int x, int y) const;
  int revealWidth(const Layout& l) const;  // the "..." button a left swipe shows at the end of a row
  void closeReveal();
#if FREEINK_CAP_TOUCH
  // A left swipe on a Day's Expense reveals a button that opens its edit menu (its Delete asks first); a long-press
  // on the row opens the same menu through the interaction table. True when the pass is used up.
  bool handleSwipe();
#endif

  // Edit menu of an Expense. Callers pass a copy without its text (expenses::withoutText: nothing to allocate, so
  // nothing to fail) since a reload frees the row; `title` is what the menu shows.
  void showExpenseMenu(const expenses::Expense& expense, const std::string& title);
  // The loaded Expense with this id, or null.
  const expenses::Expense* findExpense(const expenses::Expense& expense) const;
  // The note of the loaded Expense with this id, or empty.
  std::string noteOf(const expenses::Expense& expense) const;
  // The Category of the loaded Expense with this id, or empty (the edit menu keeps a copy without text).
  std::string categoryOf(const expenses::Expense& expense) const;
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
  int rowSel = -1;             // highlighted Expense of the Day (button navigation), -1 = none
  int focusAction = 0;         // highlighted button instead of a row: 0 none, 1 Add, 2 Summary
  int firstRow = 0;            // first Expense of the Day shown
  bool weekCollapsed = false;  // asked for; no effect side by side (layout().collapsed); render lock
  int revealedRow = -1;  // Expense of the Day whose swipe button is showing, -1 = none (changed under the render lock)
  OptionPopup optionPopup;

  // What render() draws, formatted when the month or the selected Day changes (refreshTexts, under the render lock).
  struct ViewText {
    char monthLabel[72] = {};  // "Month", or "Month  +2 in other currencies"
    char monthTotal[40] = {};
    char todayTotal[40] = {};
    char dayTotal[40] = {};
    char heading[72] = {};
    char cell[32][12] = {};  // amount label of each Day of the month, [1..31]
  };
  ViewText text;
  // The width-dependent cuts of the texts above; refitted only when a width or a text changes.
  struct Fitted {
    bool valid = false;
    int monthW = 0;
    int todayW = 0;
    int headingW = 0;
    char monthLabel[72] = {};
    char month[56] = {};
    char today[56] = {};
    char heading[80] = {};
  };
  Fitted fitted;
};
