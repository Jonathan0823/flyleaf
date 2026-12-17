#include "MonthCalendar.h"

#include <algorithm>

#include "tasks/TaskRules.h"

namespace calendar {

void shiftMonth(int& year, int& month, const int delta) {
  const int index = year * 12 + (month - 1) + delta;
  year = index / 12;
  month = index % 12 + 1;
}

void MonthCalendar::setMonth(const int year, const int month) {
  year_ = year;
  month_ = month;
  length_ = tasks::monthLength(year, month);
  firstDay_ = tasks::dayOfCivil(year, month, 1);
  firstWeekday_ = tasks::weekdayOfDay(firstDay_);
  firstColumn_ = columnOf(firstWeekday_, weekStart_);
  selected_ = 0;
}

void MonthCalendar::setWeekStart(const int firstWeekday) {
  weekStart_ = ((firstWeekday % 7) + 7) % 7;
  firstColumn_ = columnOf(firstWeekday_, weekStart_);
}

void MonthCalendar::layout(const int left, const int width, const int top, const int room, const int minCellH) {
  cellW_ = std::max(1, width / 7);
  cellH_ = std::max(minCellH, std::min(cellW_, room / 6));
  gridX_ = left + (width - cellW_ * 7) / 2;
  gridY_ = top;
}

CellRect MonthCalendar::cellRect(const int dayOfMonth) const {
  const int slot = firstColumn_ + dayOfMonth - 1;
  return CellRect{gridX_ + (slot % 7) * cellW_, gridY_ + (slot / 7 - firstRow()) * cellH_, cellW_, cellH_};
}

int MonthCalendar::dayAt(const int x, const int y) const {
  if (x < gridX_ || y < gridY_ || x >= gridX_ + cellW_ * 7) return 0;
  const int row = (y - gridY_) / cellH_;
  const int col = (x - gridX_) / cellW_;
  if (row >= shownRows()) return 0;
  const int dayOfMonth = (row + firstRow()) * 7 + col - firstColumn_ + 1;
  return (dayOfMonth >= 1 && dayOfMonth <= length_) ? dayOfMonth : 0;
}

bool MonthCalendar::tap(const int x, const int y, int64_t& day) {
  const int dayOfMonth = dayAt(x, y);
  if (dayOfMonth == 0) return false;
  selected_ = dayOfMonth;
  day = dayOf(dayOfMonth);
  return true;
}

void MonthCalendar::select(const int dayOfMonth) {
  if (dayOfMonth >= 1 && dayOfMonth <= length_) selected_ = dayOfMonth;
}

}  // namespace calendar
