#include "ExpensesActivity.h"

#include <I18n.h>
#include <Logging.h>
#include <Memory.h>

#include <algorithm>
#include <string>

#include "MappedInputManager.h"
#include "activities/ActivityManager.h"
#include "components/UITheme.h"
#include "ExpenseEntryActivity.h"
#include "focus/FocusService.h"
#include "records/SdRecordIo.h"
#include "util/LocalUtcOffset.h"
#include "util/TaskDueText.h"

namespace fui = freeink::ui;

namespace {
// Room for `count` elements in `v`, probed first: a failed allocation inside the vector would abort.
template <typename V>
bool reserveChecked(V& v, size_t count) {
  if (v.capacity() >= count) return true;
  if (!records::psram::canAllocate(count * sizeof(typename V::value_type))) return false;
  v.reserve(count);
  return true;
}
}  // namespace

ExpensesActivity::ExpensesActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
    : UiListActivity("Expenses", renderer, mappedInput), log(records::SdRecordIo::instance()) {}

void ExpensesActivity::onEnter() {
  UiListActivity::onEnter();
  reload();
  if (loadFailed) {
    LOG_ERR("EXPE", "Could not read the month's expenses");
    showMessage(StrId::STR_EXPENSES_LOAD_FAILED);
  }
  requestUpdate();
}

const char* ExpensesActivity::headerTitle() const { return tr(STR_HOME_EXPENSES); }

void ExpensesActivity::refreshClock() {
  // FocusService::now() is the trusted clock (0 until it is set); localtime_r applies the timezone.
  const int64_t now = FocusService::now();
  day = tasks::makeDayContext(now, localUtcOffsetSeconds(now));
}

void ExpensesActivity::reload() {
  refreshClock();
  expenses::MonthExpenses fresh;
  loadFailed = false;
  if (day.valid) {
    int year = 0, monthNumber = 0, dom = 0;
    tasks::civilOfDay(day.today, year, monthNumber, dom);
    loadFailed = !log.load(year, monthNumber, fresh);  // outside the render lock: it reads the card
  }
  RenderLock lock(*this);
  month = std::move(fresh);
  rebuildRowsLocked();
}

void ExpensesActivity::rebuildRowsLocked() {
  closeRouting();  // the old table maps row positions that no longer mean the same rows; the next render reopens it
  rows.clear();
  texts.clear();
  items.clear();

  const size_t shown = std::min(month.items.size(), kMaxRows);
  // Add, two totals, a message, and per Expense a row; each Expense row and each total needs text.
  const size_t capacity = shown + 4;
  if (!reserveChecked(rows, capacity) || !reserveChecked(texts, capacity * 2) || !reserveChecked(items, capacity)) {
    rows.clear();
    texts.clear();
    items.clear();
    loadFailed = true;
    return;
  }

  struct Slot {
    int labelText = -1;
    int headingText = -1;
  };
  std::vector<Slot, records::PsramAllocator<Slot>> slots;
  if (!reserveChecked(slots, capacity)) {
    loadFailed = true;
    return;
  }

  if (!day.valid) {
    rows.push_back({RowKind::Message, -1});
  } else {
    rows.push_back({RowKind::Add, -1});
    rows.push_back({RowKind::Total, 0});  // this month
    rows.push_back({RowKind::Total, 1});  // today
    monthTotalText = expenses::formatRupiah(month.total());
    todayTotalText = expenses::formatRupiah(month.totalOn(day.today));
    if (month.items.empty()) rows.push_back({RowKind::Message, -1});
    for (size_t i = 0; i < shown; ++i) rows.push_back({RowKind::Expense, static_cast<int16_t>(i)});
  }

  // Texts for the Expense rows: the label ("Rp 25.000  Food"), and a heading when the Day changes.
  slots.assign(rows.size(), Slot{});
  int64_t lastDay = INT64_MIN;
  for (size_t i = 0; i < rows.size(); ++i) {
    if (rows[i].kind != RowKind::Expense) continue;
    const expenses::Expense& e = month.items[rows[i].expense];
    std::string label = expenses::formatRupiah(e.amount) + "  " + std::string(e.category.data(), e.category.size());
    records::PsramString text;
    if (records::assignChecked(text, label)) {
      texts.push_back(std::move(text));
      slots[i].labelText = static_cast<int>(texts.size()) - 1;
    }
    if (e.day != lastDay) {
      lastDay = e.day;
      const std::string heading = e.day == day.today ? std::string(tr(STR_TASKS_TODAY)) : taskDueText(e.day, day);
      records::PsramString headingText;
      if (records::assignChecked(headingText, heading)) {
        texts.push_back(std::move(headingText));
        slots[i].headingText = static_cast<int>(texts.size()) - 1;
      }
    }
  }

  items.assign(rows.size(), fui::ListItem{});
  for (size_t i = 0; i < rows.size(); ++i) {
    fui::ListItem& item = items[i];
    item.actionValue = static_cast<int16_t>(i);
    switch (rows[i].kind) {
      case RowKind::Add:
        item.label = tr(STR_EXPENSES_ADD);
        break;
      case RowKind::Total:
        item.label = rows[i].expense == 0 ? tr(STR_EXPENSES_THIS_MONTH) : tr(STR_TASKS_TODAY);
        item.value = rows[i].expense == 0 ? monthTotalText.c_str() : todayTotalText.c_str();
        item.enabled = false;
        break;
      case RowKind::Message:
        item.label = day.valid ? tr(STR_EXPENSES_NONE) : tr(STR_TASKS_SET_CLOCK_FIRST);
        item.enabled = false;
        break;
      case RowKind::Expense: {
        const expenses::Expense& e = month.items[rows[i].expense];
        // On out of memory the row still shows the Category, without the amount text.
        item.label = slots[i].labelText >= 0 ? texts[slots[i].labelText].c_str() : e.category.c_str();
        if (!e.note.empty()) item.subtitle = e.note.c_str();
        if (slots[i].headingText >= 0) item.sectionHeading = texts[slots[i].headingText].c_str();
        break;
      }
    }
  }
  if (nav.selected >= static_cast<int>(rows.size())) nav.selected = static_cast<int>(rows.size()) - 1;
  if (nav.selected < 0) nav.selected = 0;
}

void ExpensesActivity::showMessage(StrId message) {
  const std::string ok = tr(STR_OK_BUTTON);
  const char* options[] = {ok.c_str()};
  optionPopup.showMessage("", I18N.get(message), options, 1, 0, [](int) {});  // the popup copies the text
  requestUpdate();
}

void ExpensesActivity::openEntry() {
  auto entry = makeUniqueNoThrow<ExpenseEntryActivity>(renderer, mappedInput);
  if (!entry) {
    LOG_ERR("EXPE", "OOM: entry screen");
    showMessage(StrId::STR_EXPENSES_NO_MEMORY);
    return;
  }
  startActivityForResult(std::move(entry), [this](const ActivityResult& result) {
    if (!result.isCancelled) reload();  // a saved Expense shows at once
  });
}

void ExpensesActivity::activateIndex(int index) {
  if (index < 0 || index >= static_cast<int>(rows.size())) return;
  nav.selected = index;
  app.clearTapFlash();
  if (rows[index].kind != RowKind::Add) return;
  // The Day is checked again before the tap, never on a timer (the screen must allow auto-sleep).
  const tasks::DayContext drawn = day;
  refreshClock();
  if (tasks::dayChanged(drawn, day)) {
    reload();
    requestUpdate();
    return;
  }
  if (!day.valid) {
    showMessage(StrId::STR_TASKS_SET_CLOCK_FIRST);
    return;
  }
  openEntry();
}

bool ExpensesActivity::handleCustomInput() {
  return optionPopup.handleInput(mappedInput, [this] { requestUpdate(); });
}

void ExpensesActivity::buildScreen(UiScreen& screen) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const Rect safe = UITheme::getInstance().getScreenSafeArea(renderer, true, false);
  screen.setContentMarginFromScreen(
      fui::Insets{static_cast<int16_t>(safe.y + metrics.topPadding + metrics.headerHeight),
                  static_cast<int16_t>(renderer.getScreenWidth() - (safe.x + safe.width)),
                  static_cast<int16_t>(renderer.getScreenHeight() - (safe.y + safe.height) + metrics.buttonHintsHeight),
                  static_cast<int16_t>(safe.x)});
  screen.spacer(static_cast<int16_t>(metrics.verticalSpacing));

  fui::ListProps props;
  props.items = items.data();
  props.count = static_cast<uint16_t>(items.size());
  props.action = ACTION_ROW;
  props.inputMask = fui::InputTouch;  // physical buttons stay in loop()
  syncListViewport(screen, props);
  screen.list(props);
}

void ExpensesActivity::render(RenderLock&& lock) {
  if (optionPopup.processRender(renderer, mappedInput)) return;
  UiListActivity::render(std::move(lock));
}
