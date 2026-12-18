#include "CurrencyPickerActivity.h"

#include <GfxRenderer.h>
#include <I18n.h>
#include <Logging.h>
#include <Memory.h>

#include <cstring>

#include "CrossPointSettings.h"
#include "MappedInputManager.h"
#include "components/UITheme.h"
#include "expenses/Currency.h"

namespace fui = freeink::ui;

CurrencyPickerActivity::CurrencyPickerActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
    : UiListActivity("CurrencyPicker", renderer, mappedInput) {}

void CurrencyPickerActivity::onEnter() {
  UiListActivity::onEnter();
  const size_t count = expenses::currencyCount();
  rowItems_ = makeUniqueNoThrow<freeink::ui::ListItem[]>(count);
  if (!rowItems_) {
    LOG_ERR("CURPICK", "OOM: %zu currency rows", count);
    rowCount_ = 0;
    return;  // an empty list; Back still leaves
  }
  rowCount_ = count;
  for (size_t i = 0; i < count; i++) {
    const expenses::Currency& currency = expenses::currencyAt(i);
    rowItems_[i].label = currency.code;
    // The symbol beside the code; a currency whose symbol is its code has nothing more to say.
    rowItems_[i].value = strcmp(currency.symbol, currency.code) == 0 ? nullptr : currency.symbol;
    rowItems_[i].actionValue = static_cast<int16_t>(i);
  }
  // Open on the active currency rather than the top of the list.
  const int active = expenses::currencyIndex(SETTINGS.currency);
  nav.reset(active >= 0 ? active : 0);
}

int CurrencyPickerActivity::listCount() const { return static_cast<int>(rowCount_); }

const char* CurrencyPickerActivity::headerTitle() const { return tr(STR_CURRENCY); }

void CurrencyPickerActivity::activateIndex(const int index) {
  if (index < 0 || index >= listCount()) return;
  SETTINGS.setCurrency(expenses::currencyAt(static_cast<size_t>(index)).code);
  SETTINGS.saveToFile();
  finish();
}

// Back is reported as a cancel so first-run setup can tell it from a pick.
void CurrencyPickerActivity::onBackButton() {
  ActivityResult cancelled;
  cancelled.isCancelled = true;
  setResult(std::move(cancelled));
  finish();
}

void CurrencyPickerActivity::buildScreen(UiScreen& screen) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  screen.setContentMarginFromScreen(fui::Insets{static_cast<int16_t>(metrics.topPadding + metrics.headerHeight), 0,
                                                static_cast<int16_t>(metrics.buttonHintsHeight), 0});
  screen.spacer(static_cast<int16_t>(metrics.verticalSpacing));

  fui::ListProps props;
  props.items = rowItems_.get();
  props.count = static_cast<uint16_t>(rowCount_);
  props.action = ACTION_ROW;
  props.inputMask = fui::InputTouch;  // physical buttons stay in loop()
  props.valueInset = 8;
  props.labelText = screen.theme().smallText;
  props.labelText.maxLines = 1;
  syncListViewport(screen, props);
  screen.list(props);
}
