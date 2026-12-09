#include "ExpenseDayChoice.h"

#include <I18n.h>
#include <Logging.h>
#include <Memory.h>

#include <string>

#include "activities/util/IntervalSelectionActivity.h"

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
                   renderer, mappedInput, "ExpenseDay", StrId::STR_EXPENSES_PICK_DAY, 2, 2, 366, 1, 7,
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
