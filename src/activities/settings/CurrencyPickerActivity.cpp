#include "CurrencyPickerActivity.h"

#include <GfxRenderer.h>
#include <I18n.h>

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
  rowItems_.resize(count);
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

int CurrencyPickerActivity::listCount() const { return static_cast<int>(expenses::currencyCount()); }

const char* CurrencyPickerActivity::headerTitle() const { return tr(STR_CURRENCY); }

void CurrencyPickerActivity::activateIndex(const int index) {
  if (index < 0 || index >= listCount()) return;
  const char* code = expenses::currencyAt(static_cast<size_t>(index)).code;
  strncpy(SETTINGS.currency, code, sizeof(SETTINGS.currency) - 1);
  SETTINGS.currency[sizeof(SETTINGS.currency) - 1] = '\0';
  SETTINGS.saveToFile();
  finish();
}

void CurrencyPickerActivity::buildScreen(UiScreen& screen) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  screen.setContentMarginFromScreen(fui::Insets{static_cast<int16_t>(metrics.topPadding + metrics.headerHeight), 0,
                                                static_cast<int16_t>(metrics.buttonHintsHeight), 0});
  screen.spacer(static_cast<int16_t>(metrics.verticalSpacing));

  fui::ListProps props;
  props.items = rowItems_.data();
  props.count = static_cast<uint16_t>(rowItems_.size());
  props.action = ACTION_ROW;
  props.inputMask = fui::InputTouch;  // physical buttons stay in loop()
  props.valueInset = 8;
  props.labelText = screen.theme().smallText;
  props.labelText.maxLines = 1;
  syncListViewport(screen, props);
  screen.list(props);
}
