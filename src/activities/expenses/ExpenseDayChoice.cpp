#include "ExpenseDayChoice.h"

#include <I18n.h>
#include <Logging.h>
#include <Memory.h>

#include <algorithm>
#include <string>

#include "activities/util/IntervalSelectionActivity.h"
#include "components/UITheme.h"
#include "habits/HabitClock.h"
#include "tasks/TaskRules.h"

freeink::ui::Insets expenseContentInsets(GfxRenderer& renderer) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const Rect safe = UITheme::getInstance().getScreenSafeArea(renderer, true, false);
  return freeink::ui::Insets{
      static_cast<int16_t>(safe.y + metrics.topPadding + metrics.headerHeight),
      static_cast<int16_t>(renderer.getScreenWidth() - (safe.x + safe.width)),
      static_cast<int16_t>(renderer.getScreenHeight() - (safe.y + safe.height) + metrics.buttonHintsHeight),
      static_cast<int16_t>(safe.x)};
}

void showExpenseMessage(OptionPopup& popup, StrId message) {
  const std::string ok = tr(STR_OK_BUTTON);
  const char* options[] = {ok.c_str()};
  popup.showMessage("", I18N.get(message), options, 1, 0, [](int) {});
}

// The farthest back checkDay allows: today back to the same calendar date one year earlier (29 Feb falls back to 28
// Feb).
static int maxDaysBack() {
  const int64_t today = habits::localDayContext().today;
  int year, month, dom;
  tasks::civilOfDay(today, year, month, dom);
  const int64_t oldest = tasks::dayOfCivil(year - 1, month, std::min(dom, tasks::monthLength(year - 1, month)));
  return static_cast<int>(today - oldest);
}

void askExpenseDay(Activity& host, GfxRenderer& renderer, MappedInputManager& mappedInput, OptionPopup& popup,
                   std::function<void(uint32_t daysBack)> onChosen) {
  const std::string today = tr(STR_TASKS_TODAY);
  const std::string yesterday = tr(STR_EXPENSES_YESTERDAY);
  const std::string pick = tr(STR_EXPENSES_PICK_DAY);
  const char* options[] = {today.c_str(), yesterday.c_str(), pick.c_str()};
  popup.show(tr(STR_EXPENSES_DAY), options, 3, 0,
             [&host, &renderer, &mappedInput, onChosen = std::move(onChosen)](int choice) {
               if (choice < 2) {
                 onChosen(static_cast<uint32_t>(choice));
                 return;
               }
               auto picker = makeUniqueNoThrow<IntervalSelectionActivity>(
                   renderer, mappedInput, "ExpenseDay", StrId::STR_EXPENSES_PICK_DAY, 2, 2, maxDaysBack(), 1, 7,
                   StrId::STR_EXPENSES_DAYS_AGO);
               if (!picker) {
                 LOG_ERR("EXPE", "OOM: day picker");
                 return;
               }
               auto chosen = onChosen;  // the popup may drop this callback before the picker returns
               host.startActivityForResult(std::move(picker), [chosen](const ActivityResult& result) {
                 if (!result.isCancelled) chosen(std::get<IntervalResult>(result.data).value);
               });
             });
}
