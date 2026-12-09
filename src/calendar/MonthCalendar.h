#pragma once

#include <cstdint>

// A month grid shared by the Habit detail and Expenses screens (#99). Pure geometry and selection: it knows no
// Habit or Expense types and draws nothing. The caller draws each Day cell (forEachCell) and gets the tapped
// Day back (tap). Monday first, 7 columns, only as many rows as the month needs.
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

  int year() const { return year_; }
  int month() const { return month_; }              // 1..12
  int length() const { return length_; }            // Days in the month
  int firstColumn() const { return firstColumn_; }  // weekday of the 1st, Monday = 0
  int64_t firstDay() const { return firstDay_; }    // the Day (see tasks::dayOfCivil) of the 1st
  int rows() const { return (firstColumn_ + length_ + 6) / 7; }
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

  // The day of the month (1..length) under a point, or 0 when it is not on a Day of this month.
  int dayAt(int x, int y) const;
  // A tap: selects the Day under the point and returns its Day in `day`; false (selection unchanged) on a miss.
  bool tap(int x, int y, int64_t& day);

  int selected() const { return selected_; }  // day of the month, 0 = none
  void select(int dayOfMonth);                // ignores a Day outside the month

  // Calls fn(dayOfMonth, day, CellRect) for every Day of the month, in order.
  template <typename Fn>
  void forEachCell(Fn&& fn) const {
    for (int dom = 1; dom <= length_; ++dom) fn(dom, dayOf(dom), cellRect(dom));
  }

 private:
  int year_ = 0;
  int month_ = 1;
  int length_ = 0;
  int firstColumn_ = 0;
  int64_t firstDay_ = 0;
  int gridX_ = 0;
  int gridY_ = 0;
  int cellW_ = 1;
  int cellH_ = 1;
  int selected_ = 0;
};

}  // namespace calendar
