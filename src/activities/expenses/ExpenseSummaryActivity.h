#pragma once

#include <cstdint>

#include "activities/Activity.h"
#include "components/OptionPopup.h"
#include "expenses/ExpenseCalendar.h"
#include "expenses/ExpenseLog.h"
#include "expenses/ExpenseSummary.h"
#include "tasks/TaskRules.h"

// The Expenses Summary screen (#101): one month as four cards (total so far with its share of last month, the
// per-day average, the biggest Day, the number of Expenses) and the By Category bars. It opens on the month the
// Expenses screen shows. The month arrows, or Month - / Month + (never past this month), change the month. The
// room below the Category bars is left for the Each Day chart (#102). The sums are expenses/ExpenseSummary.
//
// Battery: nothing runs on a timer. The month and the one before it are read when the screen opens and when the
// month changes (outside the render lock); a button press redraws once. Allows auto-sleep.
class ExpenseSummaryActivity final : public Activity {
 public:
  ExpenseSummaryActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, int year, int month);

  bool allowsLongIdleSleep() const override { return true; }
  void onEnter() override;
  void loop() override;
  void render(RenderLock&&) override;

 private:
  struct Layout {
    int left = 0;
    int width = 0;
    int navY = 0;  // month row
    int navH = 0;
    int arrowW = 0;
    int cardsY = 0;
    int cardW = 0;
    int cardH = 0;
    int gap = 0;
    int categoryY = 0;  // "By Category" title
    int barsY = 0;      // first Category row
    int rowH = 0;
    int barsBottom = 0;  // the Each Day chart (#102) goes below this
    int dayTitleY = 0;   // "Each Day" title
    int dayTop = 0;      // tallest bar's top
    int dayBase = 0;     // baseline; the Day labels hang below it
  };

  Layout layout() const;
  void drawCards(const Layout& l) const;
  void drawCategories(const Layout& l) const;
  void drawEachDay(const Layout& l) const;
  void refreshClock();
  // Rereads the month and the one before it (outside the render lock), then sums them under the lock.
  void reload();
  void showMessage(StrId message);
  void moveMonth(int delta);
  void handleTap(int x, int y);

  expenses::ExpenseLog log;
  expenses::MonthSpend spend;           // per-Day totals of the month, fixed storage
  expenses::CategoryTotals categories;  // sorted by amount
  tasks::DayContext day;
  int year;
  int month;
  int expenseCount = 0;
  int64_t lastMonthTotal = 0;
  bool loadFailed = false;
  OptionPopup optionPopup;
};
