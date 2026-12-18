#include "WeekStartPickerActivity.h"

#include <GfxRenderer.h>
#include <I18n.h>

#include <iterator>

#include "CrossPointSettings.h"
#include "MappedInputManager.h"
#include "calendar/WeekStart.h"
#include "components/UITheme.h"

namespace fui = freeink::ui;

namespace {
// Row order matches the calendar::kWeekStart* values, so a row index is the setting value.
constexpr StrId kRowLabels[] = {StrId::STR_WEEKDAY_MONDAY, StrId::STR_WEEKDAY_SUNDAY, StrId::STR_WEEKDAY_SATURDAY};
static_assert(std::size(kRowLabels) == calendar::kWeekStartCount, "one row per week start");
}  // namespace

WeekStartPickerActivity::WeekStartPickerActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
    : UiListActivity("WeekStartPicker", renderer, mappedInput) {}

void WeekStartPickerActivity::onEnter() {
  UiListActivity::onEnter();
  for (size_t i = 0; i < std::size(kRowLabels); i++) {
    rowItems_[i].label = I18N.get(kRowLabels[i]);
    rowItems_[i].actionValue = static_cast<int16_t>(i);
  }
  // Open on the active week start.
  nav.reset(SETTINGS.weekStart < calendar::kWeekStartCount ? SETTINGS.weekStart : 0);
}

int WeekStartPickerActivity::listCount() const { return static_cast<int>(std::size(kRowLabels)); }

const char* WeekStartPickerActivity::headerTitle() const { return tr(STR_WEEK_STARTS_ON); }

void WeekStartPickerActivity::activateIndex(const int index) {
  if (index < 0 || index >= listCount()) return;
  SETTINGS.weekStart = static_cast<uint8_t>(index);
  SETTINGS.saveToFile();
  finish();
}

void WeekStartPickerActivity::onBackButton() {
  ActivityResult cancelled;
  cancelled.isCancelled = true;
  setResult(std::move(cancelled));
  finish();
}

void WeekStartPickerActivity::buildScreen(UiScreen& screen) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  screen.setContentMarginFromScreen(fui::Insets{static_cast<int16_t>(metrics.topPadding + metrics.headerHeight), 0,
                                                static_cast<int16_t>(metrics.buttonHintsHeight), 0});
  screen.spacer(static_cast<int16_t>(metrics.verticalSpacing));

  fui::ListProps props;
  props.items = rowItems_;
  props.count = static_cast<uint16_t>(std::size(kRowLabels));
  props.action = ACTION_ROW;
  props.inputMask = fui::InputTouch;  // physical buttons stay in loop()
  props.valueInset = 8;
  props.labelText = screen.theme().smallText;
  props.labelText.maxLines = 1;
  syncListViewport(screen, props);
  screen.list(props);
}
