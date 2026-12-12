#include "TaskDueText.h"

#include <I18n.h>

#include <cstdio>

#include "tasks/DueDateFormat.h"

std::string taskNextDueText(const int64_t dueDay, const tasks::DayContext& today) {
  char text[64];
  snprintf(text, sizeof(text), tr(STR_TASKS_NEXT_DUE), taskDueText(dueDay, today).c_str());
  return text;
}

std::string taskTickNoticeText(const tasks::TickNotice& notice, const tasks::DayContext& today) {
  using Kind = tasks::TickNotice::Kind;
  switch (notice.kind) {
    case Kind::None:
      return "";
    case Kind::NextDue:
      return taskNextDueText(notice.dueDay, today);
    case Kind::SetClock:
      return tr(STR_TASKS_SET_CLOCK_FIRST);
    case Kind::Newer:
      return tr(STR_TASKS_NEWER);
    case Kind::Limit:
      return tr(STR_TASKS_LIMIT);
    case Kind::SaveFailed:
      return tr(STR_TASKS_SAVE_FAILED);
    case Kind::NoMemory:
      return tr(STR_TASKS_NO_MEMORY);
  }
  return "";
}

std::string taskDueText(const int64_t dueDay, const tasks::DayContext& today) {
  const tasks::DueLabels labels = {
      {tr(STR_WEEKDAY_SHORT_MON), tr(STR_WEEKDAY_SHORT_TUE), tr(STR_WEEKDAY_SHORT_WED), tr(STR_WEEKDAY_SHORT_THU),
       tr(STR_WEEKDAY_SHORT_FRI), tr(STR_WEEKDAY_SHORT_SAT), tr(STR_WEEKDAY_SHORT_SUN)},
      {tr(STR_MONTH_SHORT_JAN), tr(STR_MONTH_SHORT_FEB), tr(STR_MONTH_SHORT_MAR), tr(STR_MONTH_SHORT_APR),
       tr(STR_MONTH_SHORT_MAY), tr(STR_MONTH_SHORT_JUN), tr(STR_MONTH_SHORT_JUL), tr(STR_MONTH_SHORT_AUG),
       tr(STR_MONTH_SHORT_SEP), tr(STR_MONTH_SHORT_OCT), tr(STR_MONTH_SHORT_NOV), tr(STR_MONTH_SHORT_DEC)},
      tr(STR_TASKS_DUE_FORMAT),
      tr(STR_TASKS_DUE_FORMAT_YEAR),
  };
  // Without a valid clock there is no "current year": the year then stays on every date.
  int year = 0;
  if (today.valid) {
    int month = 0;
    int dayOfMonth = 0;
    tasks::civilOfDay(today.today, year, month, dayOfMonth);
  }
  return tasks::formatDueDate(dueDay, year, labels);
}
