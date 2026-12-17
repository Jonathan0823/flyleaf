#pragma once

#include <algorithm>
#include <cstdint>

#include "calendar/WeekStart.h"

// A month grid shared by the Habit detail and Expenses screens (#99). Pure geometry and selection: it knows no
// Habit or Expense types and draws nothing. The caller draws each Day cell (forEachCell) and gets the tapped
// Day back (tap). The week opens on Monday unless setWeekStart() says otherwise; 7 columns, only as many rows as the
// month needs.
namespace calendar {

struct CellRect {
  int x = 0;
  int y = 0;
  int w = 0;
  int h = 0;
};

// The month `delta` months away (may be negative), wrapping the year.
void shiftMonth(int& year, int& month, int delta);

class MonthCalendar {
 public:
  void setMonth(int year, int month);  // also clears the selected Day
  // The weekday (Monday = 0) that opens the week; Monday by default. Keeps the shown month and selection.
  void setWeekStart(int firstWeekday);
  int weekStart() const { return weekStart_; }

  int year() const { return year_; }
  int month() const { return month_; }                           // 1..12
  int length() const { return length_; }                         // Days in the month
  int firstColumn() const { return firstColumn_; }               // column of the 1st (0 = the week start)
  int64_t firstDay() const { return firstDay_; }                 // the Day (see tasks::dayOfCivil) of the 1st
  int rows() const { return (firstColumn_ + length_ + 6) / 7; }  // week rows of the month
  int64_t dayOf(int dayOfMonth) const { return firstDay_ + dayOfMonth - 1; }

  // Places the grid: its left edge and width (centred in it), its top and the room below the top. Cells are as
  // wide as width / 7 and as high as 1/6 of the room (so a month never changes the cell size), at least
  // `minCellH` and at most as high as wide.
  void layout(int left, int width, int top, int room, int minCellH);
  int gridX() const { return gridX_; }
  int gridY() const { return gridY_; }
  int cellW() const { return cellW_; }
  int cellH() const { return cellH_; }
  CellRect cellRect(int dayOfMonth) const;

  // Week mode: the grid is the single week holding the selected Day (the first week when none is), laid out
  // in its first row with the same cells as the month. Off by default; the Habit screen never turns it on.
  void setWeekOnly(bool on) { weekOnly_ = on; }
  int shownRows() const { return weekOnly_ ? 1 : rows(); }  // rows drawn and hit-tested

  // The day of the month (1..length) under a point, or 0 when it is not on a Day of this month.
  int dayAt(int x, int y) const;
  // A tap: selects the Day under the point and returns its Day in `day`; false (selection unchanged) on a miss.
  bool tap(int x, int y, int64_t& day);

  int selected() const { return selected_; }  // day of the month, 0 = none
  void select(int dayOfMonth);                // ignores a Day outside the month

  // Calls fn(dayOfMonth, day, CellRect) for every Day shown (the month, or the selected week), in order.
  template <typename Fn>
  void forEachCell(Fn&& fn) const {
    const int last = lastShown();
    for (int dom = firstShown(); dom <= last; ++dom) fn(dom, dayOf(dom), cellRect(dom));
  }

 private:
  int firstRow() const { return weekOnly_ && selected_ > 0 ? (firstColumn_ + selected_ - 1) / 7 : 0; }
  int firstShown() const { return weekOnly_ ? std::max(1, firstRow() * 7 - firstColumn_ + 1) : 1; }
  int lastShown() const { return weekOnly_ ? std::min(length_, firstRow() * 7 + 7 - firstColumn_) : length_; }

  int year_ = 0;
  int month_ = 1;
  int length_ = 0;
  int firstColumn_ = 0;
  int firstWeekday_ = 0;  // weekday of the 1st, Monday = 0
  int weekStart_ = 0;
  int64_t firstDay_ = 0;
  int gridX_ = 0;
  int gridY_ = 0;
  int cellW_ = 1;
  int cellH_ = 1;
  int selected_ = 0;
  bool weekOnly_ = false;
};

}  // namespace calendar
