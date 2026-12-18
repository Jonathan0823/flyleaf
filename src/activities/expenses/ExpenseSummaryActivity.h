#pragma once

#include <FreeInkUI.h>

#include <cstdint>

#include "activities/Activity.h"
#include "components/OptionPopup.h"
#include "components/UiAppHost.h"
#include "expenses/ExpenseCalendar.h"
#include "expenses/ExpenseLog.h"
#include "expenses/ExpenseSummary.h"
#include "tasks/TaskRules.h"

// The Expenses Summary screen (#101): one month as four cards (total so far with its share of last month, the
// per-day average, the biggest Day, the number of Expenses), the By Category bars and the Each Day chart (#102). It
// opens on the month the Expenses screen shows. The month arrows, or Month - / Month + (never past this month),
// change the month. Portrait stacks the sections; when that leaves too little height (Desk, 480 high) the cards and
// the chart go left and the Categories right. Categories that don't fit fold into one "+N others" row (a bar, the
// summed amount and share), so the rows always add up to the month's total; the collapsed section never pages.
// Tapping By Category, or Confirm, expands it: every Category on its own row, the chart hidden, then the cards too when
// the rows still don't fit, then paged by Up / Down or a tap on the position line. Back collapses it. The sums are
// expenses/ExpenseSummary.
//
// Battery: nothing runs on a timer. The month and the one before it are read when the screen opens and when the
// month changes (outside the render lock); a button press redraws once. Allows auto-sleep.
class ExpenseSummaryActivity final : public Activity, private UiAppHost {
 public:
  ExpenseSummaryActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, int year, int month);

  bool allowsLongIdleSleep() const override { return true; }
  void closeTouchRouting() override { closeRouting(); }
  void onEnter() override;
  void loop() override;
  void render(RenderLock&&) override;

 private:
  // One action for every touch control; the event value says which (the month arrows).
  static constexpr freeink::ui::ActionId ACTION_SUMMARY = 1;
  enum Control : int16_t { MonthPrev = 0, MonthNext = 1, CategoryToggle = 2, CategoryPage = 3 };
  static void screenTrampoline(UiScreen& screen, void* user);
  static void onAction(const freeink::ui::ActionEvent& event, void* user);
  void publishControls(UiScreen& screen) const;

  struct Layout {
    int left = 0;
    int width = 0;
    int navY = 0;  // month row
    int navH = 0;
    int arrowW = 0;
    int cardsY = 0;
    int cardW = 0;
    int catX = 0;  // the By Category section (the right column when side by side)
    int catW = 0;
    int chartX = 0;  // the Each Day chart
    int chartW = 0;
    bool sideBySide = false;
    bool showCards = true;  // expanded By Category hides the chart, then the cards, as the Categories need room
    bool showChart = true;
    bool paged = false;  // expanded and still too many: pages of `pageRows` Categories and a position line
    int pageRows = 0;
    int cardH = 0;
    int gap = 0;
    int categoryY = 0;  // "By Category" title
    int barsY = 0;      // first Category row
    int rowH = 0;
    int barsBottom = 0;  // the last Category row ends here
    int dayTitleY = 0;   // "Each Day" title
    int dayTop = 0;      // tallest bar's top
    int dayBase = 0;     // baseline; the Day labels hang below it
  };

  Layout layout() const;
  void drawCards(const Layout& l) const;
  void drawCategories(const Layout& l) const;
  void drawEachDay(const Layout& l) const;
  // Rereads the month and the one before it (outside the render lock) and sums them for the month `targetYear` /
  // `targetMonth`, then publishes the month, the clock and every sum together under the lock.
  void reload(int targetYear, int targetMonth);
  void showMessage(StrId message);
  void moveMonth(int delta);
  int categoryFit(const Layout& l) const;  // Category rows that fit (a fold row included)
  // Folds the Categories for `l`, the layout being drawn; under the render lock. The "+N others" texts are
  // formatted again only when the fold changed (or the month did), so an unchanged repaint allocates nothing.
  void refreshFold(const Layout& l);
  void toggleExpanded();
  void movePage(int delta, bool wrap = true);  // the expanded Categories shown; buttons wrap round, swipes stop

  // The display text of the cards, formatted when the month loads so a repaint allocates nothing.
  struct CardText {
    char value[40] = {};
    char sub[48] = {};
  };

  expenses::ExpenseLog log;
  expenses::MonthSpend spend;           // per-Day totals of the month, fixed storage
  expenses::CategoryTotals categories;  // sorted by amount
  tasks::DayContext day;
  int year;
  int month;
  CardText cardText[4];
  bool expanded = false;        // By Category lists every Category, hiding the chart (and the cards when needed)
  int firstCategory = 0;        // first Category of the page shown while paged
  expenses::CategoryFold fold;  // the Categories drawn and the ones folded into "+N others", set by refreshFold
  bool foldStale = true;        // the month changed: the fold texts are formatted again
  char foldName[24] = {};       // "+5 others"
  char foldLabel[32] = {};      // "230k  12%"
  int expenseCount = 0;
  int64_t lastMonthTotal = 0;
  bool loadFailed = false;
  OptionPopup optionPopup;
};
