#include "WeekdayPickerActivity.h"

#include <I18n.h>

#include "CrossPointSettings.h"
#include "I18nKeys.h"
#include "calendar/WeekStart.h"
#include "components/UITheme.h"

namespace fui = freeink::ui;

namespace {
constexpr StrId kDayNames[] = {StrId::STR_WEEKDAY_MONDAY,   StrId::STR_WEEKDAY_TUESDAY, StrId::STR_WEEKDAY_WEDNESDAY,
                               StrId::STR_WEEKDAY_THURSDAY, StrId::STR_WEEKDAY_FRIDAY,  StrId::STR_WEEKDAY_SATURDAY,
                               StrId::STR_WEEKDAY_SUNDAY};
}  // namespace

const char* WeekdayPickerActivity::dayName(const int mondayFirst) {
  return I18N.get(kDayNames[mondayFirst < 0 ? 0 : (mondayFirst > 6 ? 6 : mondayFirst)]);
}

WeekdayPickerActivity::WeekdayPickerActivity(GfxRenderer& renderer, MappedInputManager& mappedInput,
                                             const uint8_t initialMask)
    : UiListActivity("WeekdayPicker", renderer, mappedInput),
      mask(static_cast<uint8_t>(initialMask & 0x7f)),
      first(calendar::firstWeekday(SETTINGS.weekStart)) {}

void WeekdayPickerActivity::onEnter() {
  UiListActivity::onEnter();
  for (int i = 0; i < kDays; ++i) {
    rowItems[i].label = dayName(calendar::weekdayAt(i, first));
    rowItems[i].actionValue = static_cast<int16_t>(i);
  }
  rowItems[kDoneRow].label = tr(STR_DONE);
  rowItems[kDoneRow].actionValue = static_cast<int16_t>(kDoneRow);
}

const char* WeekdayPickerActivity::headerTitle() const { return tr(STR_TASKS_REPEAT_ON); }

void WeekdayPickerActivity::activateIndex(const int index) {
  if (index < 0 || index > kDoneRow) return;
  nav.selected = index;
  app.clearTapFlash();  // the row stays on screen with a new checkbox state
  if (index == kDoneRow) {
    if (mask == 0) return;  // a rule needs at least one day
    setResult(IntervalResult{mask});
    finish();
    return;
  }
  mask = static_cast<uint8_t>(mask ^ (1u << calendar::weekdayAt(index, first)));
  requestUpdate();
}

void WeekdayPickerActivity::onBackButton() {
  ActivityResult result;
  result.isCancelled = true;
  setResult(std::move(result));
  finish();
}

void WeekdayPickerActivity::buildScreen(UiScreen& screen) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  screen.setContentMarginFromScreen(fui::Insets{static_cast<int16_t>(metrics.topPadding + metrics.headerHeight), 0,
                                                static_cast<int16_t>(metrics.buttonHintsHeight), 0});
  screen.spacer(static_cast<int16_t>(metrics.verticalSpacing));
  for (int i = 0; i < kDays; ++i) GUI.setCheckboxRow(rowItems[i], (mask & (1u << calendar::weekdayAt(i, first))) != 0);

  fui::ListProps props;
  props.items = rowItems;
  props.count = kDays + 1;
  props.action = ACTION_ROW;
  props.inputMask = fui::InputTouch;  // physical buttons stay in loop()
  syncListViewport(screen, props);
  applyFlyleafRowStyle(screen, props);
  screen.list(props);
}
