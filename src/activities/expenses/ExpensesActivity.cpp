#include "ExpensesActivity.h"

#include <I18n.h>
#include <Logging.h>
#include <Memory.h>

#include <algorithm>
#include <string>

#include "ExpenseDayChoice.h"
#include "ExpenseEntryActivity.h"
#include "MappedInputManager.h"
#include "activities/ActivityManager.h"
#include "activities/util/KeyboardEntryActivity.h"
#include "components/UITheme.h"
#include "focus/FocusService.h"
#include "habits/HabitLinker.h"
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
    : UiListActivity("Expenses", renderer, mappedInput, /*wantsTouchLongPress=*/true),
      log(records::SdRecordIo::instance()) {}

void ExpensesActivity::onEnter() {
  UiListActivity::onEnter();
  reload();  // surfaces a failed read itself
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
    if (viewYear == 0) {
      viewYear = year;
      viewMonth = monthNumber;
    }
    viewingNow = viewYear == year && viewMonth == monthNumber;
    // A month move cut short by a failure or a power cut is finished first, so no Expense counts twice.
    if (log.resumeMove() != expenses::ExpenseLog::Result::Ok) LOG_ERR("EXPE", "Could not finish a month move");
    loadFailed = !log.load(viewYear, viewMonth, fresh);  // outside the render lock: it reads the card
  }
  RenderLock lock(*this);
  month = std::move(fresh);
  rebuildRowsLocked();
  if (loadFailed) {
    // Every reload says so: a failed read must not pass for an empty month. A missing file is not a failure.
    LOG_ERR("EXPE", "Could not read the month's expenses");
    showMessage(StrId::STR_EXPENSES_LOAD_FAILED);
  }
}

void ExpensesActivity::rebuildRowsLocked() {
  closeRouting();  // the old table maps row positions that no longer mean the same rows; the next render reopens it
  rows.clear();
  texts.clear();
  items.clear();

  const size_t shown = month.items.size();  // every Expense of the month stays reachable
  // At most 6 fixed rows (Add, Earlier, Later, two totals, a message) plus one per Expense; two texts per Expense.
  const size_t capacity = shown + 6;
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
    rows.push_back({RowKind::Earlier, -1});
    if (!viewingNow) rows.push_back({RowKind::Later, -1});
    rows.push_back({RowKind::Total, 0});                  // the month shown
    if (viewingNow) rows.push_back({RowKind::Total, 1});  // today
    monthTotalText = expenses::formatRupiah(month.total());
    todayTotalText = expenses::formatRupiah(month.totalOn(day.today));
    char name[16];
    snprintf(name, sizeof(name), "%04d-%02d", viewYear, viewMonth);
    monthName = name;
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
        item.label = rows[i].expense == 1 ? tr(STR_TASKS_TODAY)
                     : viewingNow         ? tr(STR_EXPENSES_THIS_MONTH)
                                          : monthName.c_str();
        item.value = rows[i].expense == 0 ? monthTotalText.c_str() : todayTotalText.c_str();
        item.enabled = false;
        break;
      case RowKind::Earlier:
        item.label = tr(STR_EXPENSES_EARLIER);
        break;
      case RowKind::Later:
        item.label = tr(STR_EXPENSES_LATER);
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
  showExpenseMessage(optionPopup, message);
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
  if (rows[index].kind == RowKind::Earlier || rows[index].kind == RowKind::Later) {
    moveMonth(rows[index].kind == RowKind::Earlier ? -1 : 1);
    return;
  }
  if (rows[index].kind == RowKind::Expense) {
    onRowLongPress(index);  // Confirm or a tap opens the same edit menu as a long-press
    return;
  }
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

void ExpensesActivity::moveMonth(int delta) {
  // Any earlier month can be shown (an Expense keeps its Day after the 12 months a new Day may go back have
  // passed); nothing is later than this month.
  int month0 = viewYear * 12 + (viewMonth - 1) + delta;
  int year = month0 / 12;
  const int monthNumber = month0 % 12 + 1;
  int nowYear = 0, nowMonth = 0, dom = 0;
  tasks::civilOfDay(day.today, nowYear, nowMonth, dom);
  const int nowIndex = nowYear * 12 + nowMonth;
  const int viewIndex = year * 12 + monthNumber;
  if (viewIndex > nowIndex || year < 1970) return;
  viewYear = year;
  viewMonth = monthNumber;
  nav.selected = 0;
  reload();
  requestUpdate();
}

void ExpensesActivity::showResult(expenses::ExpenseLog::Result result) {
  using Result = expenses::ExpenseLog::Result;
  switch (result) {
    case Result::Ok:
      return;
    case Result::NoClock:
      showMessage(StrId::STR_TASKS_SET_CLOCK_FIRST);
      return;
    case Result::BadDay:
      showMessage(StrId::STR_EXPENSES_BAD_DAY);
      return;
    case Result::OutOfMemory:
      showMessage(StrId::STR_EXPENSES_NO_MEMORY);
      return;
    case Result::BadAmount:
    case Result::BadCategory:
    case Result::NewerSchema:
    case Result::TooLarge:
    case Result::IoError:
    case Result::NotFound:
      showMessage(StrId::STR_EXPENSES_SAVE_FAILED);
      return;
  }
}

void ExpensesActivity::onRowLongPress(int index) {
  if (index < 0 || index >= static_cast<int>(rows.size()) || rows[index].kind != RowKind::Expense) return;
  app.clearTapFlash();
  const expenses::Expense& row = month.items[rows[index].expense];
  const std::string title =
      expenses::formatRupiah(row.amount) + "  " + std::string(row.category.data(), row.category.size());
  showExpenseMenu(expenses::withoutText(row), title);  // a copy: the menu outlives a reload
}

#if FREEINK_CAP_TOUCH
bool ExpensesActivity::canSwipeDelete(int index) const {
  return index >= 0 && index < static_cast<int>(rows.size()) && rows[index].kind == RowKind::Expense;
}
#endif

std::string ExpensesActivity::noteOf(const expenses::Expense& expense) const {
  const auto it = std::find_if(month.items.begin(), month.items.end(),
                               [&](const expenses::Expense& e) { return std::string_view(e.id) == expense.id; });
  return it == month.items.end() ? std::string() : std::string(it->note.data(), it->note.size());
}

void ExpensesActivity::showExpenseMenu(const expenses::Expense& expense, const std::string& title) {
  refreshClock();
  if (!day.valid) {
    showMessage(StrId::STR_TASKS_SET_CLOCK_FIRST);
    return;
  }
  const std::string amount = tr(STR_EXPENSES_AMOUNT);
  const std::string category = tr(STR_EXPENSES_CATEGORY);
  const std::string note = tr(STR_EXPENSES_NOTE);
  const std::string dayLabel = tr(STR_EXPENSES_DAY);
  const std::string del = tr(STR_DELETE);
  const char* options[] = {amount.c_str(), category.c_str(), note.c_str(), dayLabel.c_str(), del.c_str()};
  optionPopup.show(tr(STR_HOME_EXPENSES), title.c_str(), options, 5, 0, [this, expense](int choice) {
    // A popup shown below replaces this callback and its captures; `expense` is used before any such call.
    switch (choice) {
      case 0:
        startEntryEdit(expense, ExpenseEntryActivity::Mode::EditAmount);
        return;
      case 1:
        startEntryEdit(expense, ExpenseEntryActivity::Mode::EditCategory);
        return;
      case 2:
        askNote(expense);
        return;
      case 3: {
        const expenses::Expense copy = expense;
        askExpenseDay(*this, renderer, mappedInput, optionPopup, [this, copy](uint32_t daysBack) {
          refreshClock();
          expenses::ExpenseLog::Edit change;
          change.day = day.today - static_cast<int64_t>(daysBack);
          editWith(copy, change);
        });
        return;
      }
      default:
        askDelete(expense);
        return;
    }
  });
  requestUpdate();
}

void ExpensesActivity::startEntryEdit(const expenses::Expense& expense, ExpenseEntryActivity::Mode mode) {
  auto entry = makeUniqueNoThrow<ExpenseEntryActivity>(renderer, mappedInput, mode, &expense);
  if (!entry) {
    LOG_ERR("EXPE", "OOM: entry screen");
    showMessage(StrId::STR_EXPENSES_NO_MEMORY);
    return;
  }
  startActivityForResult(std::move(entry), [this](const ActivityResult& result) {
    if (!result.isCancelled) reload();
  });
}

void ExpensesActivity::askNote(const expenses::Expense& expense) {
  auto keyboard = makeUniqueNoThrow<KeyboardEntryActivity>(renderer, mappedInput, tr(STR_EXPENSES_NOTE),
                                                           noteOf(expense), expenses::kMaxNoteBytes, InputType::Text);
  if (!keyboard) {
    LOG_ERR("EXPE", "OOM: keyboard");
    showMessage(StrId::STR_EXPENSES_NO_MEMORY);
    return;
  }
  const expenses::Expense copy = expense;
  startActivityForResult(std::move(keyboard), [this, copy](const ActivityResult& result) {
    if (result.isCancelled) return;
    expenses::ExpenseLog::Edit change;
    change.note = std::get<KeyboardResult>(result.data).text;
    editWith(copy, change);
  });
}

void ExpensesActivity::askDelete(const expenses::Expense& expense) {
  const std::string del = tr(STR_DELETE);
  const std::string cancel = tr(STR_CANCEL);
  const char* options[] = {del.c_str(), cancel.c_str()};
  const expenses::Expense copy = expense;
  optionPopup.showMessage("", tr(STR_EXPENSES_DELETE_ASK), options, 2, 1, [this, copy](int choice) {
    if (choice != 0) return;
    refreshClock();
    const auto result = log.remove(day, copy);
    reload();
    requestUpdate();
    showResult(result);
  });
  requestUpdate();
}

void ExpensesActivity::editWith(const expenses::Expense& expense, const expenses::ExpenseLog::Edit& change) {
  refreshClock();
  const auto result = log.edit(day, expense, change);
  // An Expense moved onto a Day ticks the Habits linked to Expenses (other edits stay on their Day).
  if (result == expenses::ExpenseLog::Result::Ok && change.day) habitlinker::onExpenseSaved(*change.day);
  reload();  // a moved Expense leaves this month at once
  requestUpdate();
  showResult(result);
}

bool ExpensesActivity::handleCustomInput() {
  return optionPopup.handleInput(mappedInput, [this] { requestUpdate(); });
}

void ExpensesActivity::buildScreen(UiScreen& screen) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  screen.setContentMarginFromScreen(expenseContentInsets(renderer));
  screen.spacer(static_cast<int16_t>(metrics.verticalSpacing));

  fui::ListProps props;
  props.items = items.data();
  props.count = static_cast<uint16_t>(items.size());
  props.action = ACTION_ROW;
  props.inputMask = fui::InputTouch | fui::InputLongPress;  // physical buttons stay in loop()
  syncListViewport(screen, props);
#if FREEINK_CAP_TOUCH
  configureSwipeDelete(screen, props);
#endif
  screen.list(props);
}

void ExpensesActivity::render(RenderLock&& lock) {
  if (optionPopup.processRender(renderer, mappedInput)) return;
  UiListActivity::render(std::move(lock));
}
