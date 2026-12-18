#include "RecentExpenses.h"

#include <Logging.h>

#include <utility>

#include "day/Day.h"
#include "focus/FocusService.h"
#include "records/SdRecordIo.h"
#include "tasks/TaskRules.h"

bool loadRecentExpenses(expenses::ExpenseLog& log, expenses::MonthExpenses::List& out) {
  out.clear();
  const tasks::DayContext ctx = localday::contextAt(FocusService::now());
  if (!ctx.valid) return false;
  int year = 0, month = 0, dayOfMonth = 0;
  tasks::civilOfDay(ctx.today, year, month, dayOfMonth);
  int previousYear = year;
  int previousMonth = month - 1;
  if (previousMonth < 1) {
    previousMonth = 12;
    --previousYear;
  }
  if (log.resumeMove() != expenses::ExpenseLog::Result::Ok) {
    LOG_ERR("EXPE", "Could not finish a month move");  // both months may hold the moved Expense: no past notes
    return false;
  }
  const int years[] = {year, previousYear};
  const int months[] = {month, previousMonth};
  for (int i = 0; i < 2; ++i) {
    expenses::MonthExpenses loaded;
    if (!log.load(years[i], months[i], loaded)) {
      LOG_ERR("EXPE", "Could not read %d-%02d for past notes", years[i], months[i]);
      out.clear();
      return false;
    }
    for (expenses::Expense& e : loaded.items) {
      if (!records::reserveOneMore(out)) {
        LOG_ERR("EXPE", "OOM: past notes");
        out.clear();
        return false;
      }
      out.push_back(std::move(e));
    }
  }
  return true;
}
