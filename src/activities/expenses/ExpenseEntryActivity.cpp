#include "ExpenseEntryActivity.h"

#include <GfxRenderer.h>
#include <I18n.h>
#include <Logging.h>
#include <Memory.h>
#include <esp_random.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>

#include "ExpenseDayChoice.h"
#include "MappedInputManager.h"
#include "NotePickerActivity.h"
#include "SelectedCurrency.h"
#include "activities/util/KeyboardEntryActivity.h"
#include "components/UITheme.h"
#include "day/Day.h"
#include "focus/FocusService.h"
#include "fontIds.h"
#include "habits/HabitLinker.h"
#include "records/SdRecordIo.h"
#include "tasks/TaskRules.h"

namespace fui = freeink::ui;

namespace {
constexpr int kReadoutHeight = 84;
constexpr int16_t kGridGap = 12;
constexpr int kGridColumns = 3;
constexpr const char* kPadLabels[] = {"1", "2", "3", "4", "5", "6", "7", "8", "9", "000", "0", "<"};
constexpr int kPadValues[] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 100, 0, 101};
constexpr int kThousandsPad = 9;  // the "000" key; a currency with decimals shows "." there instead

constexpr unsigned long kHoldConfirmMs = 700;

uint32_t randomBits() { return esp_random() & 0x3FFFFFFFu; }
}  // namespace

ExpenseEntryActivity::ExpenseEntryActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, Mode mode,
                                           const expenses::Expense* editing, std::optional<int64_t> initialDay)
    : Activity("ExpenseEntry", renderer, mappedInput),
      UiAppHost(renderer),
      mode(mode),
      categories(records::SdRecordIo::instance()),
      log(records::SdRecordIo::instance()) {
  // Only the plain members: the edits read the id, the Day and the amount, and the text could fail to allocate.
  if (editing) this->editing = expenses::withoutText(*editing);
  if (initialDay) pendingDay = *initialDay;
}

void ExpenseEntryActivity::onEnter() {
  Activity::onEnter();
  step = mode == Mode::EditCategory ? Step::Category : Step::Amount;
  // New Expenses use the setting; editing keeps the record's own currency.
  entry = expenses::AmountEntry{mode == Mode::Add ? selectedCurrency() : expenses::currencyOf(editing)};
  if (mode != Mode::Add) seedEntry();
  highlight = 0;
  pageFirst = 0;
  highlightShown = !mappedInput.hasTouch();  // touch boards: hidden until a button press
  categoriesLoaded = categories.load(FocusService::now(), randomBits());
  if (mode == Mode::Add) loadRecentExpenses();
  resetUi();
  app.on(ACTION_KEY, &ExpenseEntryActivity::onKeyEvent, this);
  app.on(ACTION_NEXT, &ExpenseEntryActivity::onNextEvent, this);
  app.on(ACTION_CATEGORY, &ExpenseEntryActivity::onCategoryEvent, this);
  app.on(ACTION_MORE, &ExpenseEntryActivity::onMoreEvent, this);
  app.on(ACTION_ADD_CATEGORY, &ExpenseEntryActivity::onAddCategoryEvent, this);
  app.on(ACTION_PAGE, &ExpenseEntryActivity::onPageEvent, this);
  app.setScreen(&ExpenseEntryActivity::screenTrampoline, this);
  if (!categoriesLoaded) {
    LOG_ERR("EXPE", "Could not read the Categories file");
    showMessage(StrId::STR_EXPENSES_LOAD_FAILED);
  }
  requestUpdate();
}

void ExpenseEntryActivity::screenTrampoline(UiScreen& screen, void* user) {
  static_cast<ExpenseEntryActivity*>(user)->buildScreen(screen);
}

void ExpenseEntryActivity::onKeyEvent(const fui::ActionEvent& event, void* user) {
  auto* self = static_cast<ExpenseEntryActivity*>(user);
  self->app.clearTapFlash();
  self->pressKey(event.value);
}

void ExpenseEntryActivity::onNextEvent(const fui::ActionEvent&, void* user) {
  auto* self = static_cast<ExpenseEntryActivity*>(user);
  self->app.clearTapFlash();
  self->goNext();
}

void ExpenseEntryActivity::onCategoryEvent(const fui::ActionEvent& event, void* user) {
  auto* self = static_cast<ExpenseEntryActivity*>(user);
  self->app.clearTapFlash();
  if (event.longPress) {
    self->openCategoryMenu(event.value);
  } else {
    self->pickCategory(event.value);
  }
}

void ExpenseEntryActivity::onMoreEvent(const fui::ActionEvent&, void* user) {
  auto* self = static_cast<ExpenseEntryActivity*>(user);
  self->app.clearTapFlash();
  self->openMore();
}

void ExpenseEntryActivity::onAddCategoryEvent(const fui::ActionEvent&, void* user) {
  auto* self = static_cast<ExpenseEntryActivity*>(user);
  self->app.clearTapFlash();
  self->addCategory();
}

void ExpenseEntryActivity::onPageEvent(const fui::ActionEvent& event, void* user) {
  auto* self = static_cast<ExpenseEntryActivity*>(user);
  self->app.clearTapFlash();
  if (self->turnPage(event.value < 0 ? -1 : 1, /*wrap=*/false)) self->requestUpdate();
}

int ExpenseEntryActivity::tileCount() const {
  return static_cast<int>(std::min(categories.names().size(), expenses::kMaxCategories));
}

expenses::ExpensePage ExpenseEntryActivity::categoryPage() const {
  return expenses::pageAt(tileCount(), kTilesPerPage, pageFirst);
}

// Caller holds the render lock. A highlighted tile always shows; on a footer stop the page stays where it is.
void ExpenseEntryActivity::followHighlight() {
  const int tiles = tileCount();
  if (highlight >= 0 && highlight < tiles) {
    pageFirst = expenses::pageAt(tiles, kTilesPerPage, highlight).first;
  } else {
    pageFirst = categoryPage().first;  // clamped into the list after an edit
  }
}

// Turns the Category page; button focus on a tile moves to the first tile of the new page. False when nothing moved.
bool ExpenseEntryActivity::turnPage(const int delta, const bool wrap) {
  if (step != Step::Category) return false;
  {
    RenderLock lock(*this);
    const int tiles = tileCount();
    const expenses::ExpensePage next = expenses::stepPage(tiles, kTilesPerPage, pageFirst, delta, wrap);
    if (!next.paged || next.first == pageFirst) return false;
    pageFirst = next.first;
    if (highlight >= 0 && highlight < tiles) highlight = next.first;
    closeRouting();  // the tiles the table indexes changed
  }
  return true;
}

int ExpenseEntryActivity::stepCount() const {
  if (step == Step::Amount) return kPadKeys + 1;
  return static_cast<int>(categories.names().size()) + (showsMore() ? 2 : 1);
}

void ExpenseEntryActivity::moveHighlight(int delta) {
  const int count = stepCount();
  if (count <= 0) return;
  {
    RenderLock lock(*this);
    if (highlightShown) {
      if (step == Step::Category) {
        highlight = expenses::stepCategoryFocus(tileCount(), kTilesPerPage, count - tileCount(), highlight, delta,
                                                kGridColumns);
        followHighlight();
        closeRouting();  // the page may have changed
      } else {
        highlight = std::clamp(highlight + delta, 0, count - 1);
      }
    }
    highlightShown = true;  // the first press only shows where the highlight is
  }
  requestUpdate();
}

void ExpenseEntryActivity::activateHighlight() {
  if (step == Step::Amount) {
    if (highlight == kNextIndex) {
      goNext();
    } else if (highlight >= 0 && highlight < kPadKeys) {
      pressKey(padValue(highlight));
    }
    return;
  }
  if (showsMore() && highlight == moreIndex()) {
    openMore();
    return;
  }
  if (step == Step::Category && highlight == addIndex()) {
    addCategory();
    return;
  }
  pickCategory(highlight);
}

void ExpenseEntryActivity::pressKey(int value) {
  if (step != Step::Amount) return;
  {
    RenderLock lock(*this);
    if (value == kKeyThousands) {
      entry.thousands();
    } else if (value == kKeyPoint) {
      entry.point();
    } else if (value == kKeyDelete) {
      entry.backspace();
    } else {
      entry.digit(value);
    }
  }
  requestUpdate();
}

const char* ExpenseEntryActivity::padLabel(const int index) const {
  return index == kThousandsPad && entry.decimals() > 0 ? "." : kPadLabels[index];
}

int ExpenseEntryActivity::padValue(const int index) const {
  return index == kThousandsPad && entry.decimals() > 0 ? kKeyPoint : kPadValues[index];
}

// Types the saved amount (minor units) into the pad: "4.5" for 450 cents, "25000" for rupiah.
void ExpenseEntryActivity::seedEntry() {
  const int64_t perMajor = expenses::minorPerMajor(expenses::currencyOf(editing));
  const int64_t amount = std::max<int64_t>(editing.amount, 0);
  for (const char c : std::to_string(amount / perMajor)) entry.digit(c - '0');
  int64_t fraction = amount % perMajor;
  if (fraction == 0) return;
  entry.point();
  int digits = entry.decimals();
  while (fraction % 10 == 0) {  // no trailing zeros: 4.50 is typed as 4.5
    fraction /= 10;
    --digits;
  }
  const std::string fractionText = std::to_string(fraction);
  for (int i = static_cast<int>(fractionText.size()); i < digits; ++i) entry.digit(0);  // leading zeros: 4.05
  for (const char c : fractionText) entry.digit(c - '0');
}

void ExpenseEntryActivity::goNext() {
  if (step != Step::Amount || !entry.canContinue()) return;
  if (mode == Mode::EditAmount) {
    const int64_t now = FocusService::now();
    expenses::ExpenseLog::Edit change;
    change.amount = entry.value();
    finishWith(log.edit(localday::contextAt(now), editing, change));
    return;
  }
  if (categories.names().empty()) {
    showMessage(StrId::STR_EXPENSES_LOAD_FAILED);
    return;
  }
  {
    RenderLock lock(*this);
    closeRouting();  // the pad's hit table does not describe the grid
    step = Step::Category;
    highlight = 0;
    pageFirst = 0;
  }
  requestUpdate();
}

void ExpenseEntryActivity::goBack() {
  if (step == Step::Category && mode != Mode::EditCategory) {
    {
      RenderLock lock(*this);
      closeRouting();
      step = Step::Amount;
      highlight = kNextIndex;
    }
    requestUpdate();
    return;
  }
  ActivityResult cancelled;
  cancelled.isCancelled = true;
  setResult(std::move(cancelled));
  finish();
}

void ExpenseEntryActivity::pickCategory(int index) {
  const auto& names = categories.names();
  if (step != Step::Category || index < 0 || index >= static_cast<int>(names.size())) return;
  const std::string category(names[index].data(), names[index].size());  // a copy: the list can change
  // A note set under More is kept as it is; otherwise past notes of the Category open the Note step.
  if (mode == Mode::Add && pendingNote.empty()) {
    std::vector<std::string> notes = expenses::recentNotes(recentExpenses, category, NotePickerActivity::kMaxNotes);
    if (!notes.empty()) {
      openNoteStep(category, std::move(notes));
      return;
    }
  }
  saveWithCategory(category, pendingNote);
}

// Reads this month's and last month's Expenses (counted from Today, also when an earlier Day is chosen under More)
// once. Outside the render lock: it reads the card. Any failure leaves no past notes; saving is never blocked.
void ExpenseEntryActivity::loadRecentExpenses() {
  recentExpenses.clear();
  const tasks::DayContext ctx = localday::contextAt(FocusService::now());
  if (!ctx.valid) return;
  int year = 0, month = 0, dayOfMonth = 0;
  tasks::civilOfDay(ctx.today, year, month, dayOfMonth);
  int previousYear = year;
  int previousMonth = month - 1;
  if (previousMonth < 1) {
    previousMonth = 12;
    --previousYear;
  }
  if (log.resumeMove() != expenses::ExpenseLog::Result::Ok) LOG_ERR("EXPE", "Could not finish a month move");
  const int years[] = {year, previousYear};
  const int months[] = {month, previousMonth};
  for (int i = 0; i < 2; ++i) {
    expenses::MonthExpenses loaded;
    if (!log.load(years[i], months[i], loaded)) {
      LOG_ERR("EXPE", "Could not read %d-%02d for past notes", years[i], months[i]);
      recentExpenses.clear();
      return;
    }
    for (expenses::Expense& e : loaded.items) {
      if (!records::reserveOneMore(recentExpenses)) {
        LOG_ERR("EXPE", "OOM: past notes");
        recentExpenses.clear();
        return;
      }
      recentExpenses.push_back(std::move(e));
    }
  }
}

void ExpenseEntryActivity::openNoteStep(const std::string& category, std::vector<std::string> notes) {
  auto picker = makeUniqueNoThrow<NotePickerActivity>(renderer, mappedInput, category, std::move(notes));
  if (!picker) {
    LOG_ERR("EXPE", "OOM: note picker");
    saveWithCategory(category, pendingNote);  // never a blocked save
    return;
  }
  startActivityForResult(std::move(picker), [this, category](const ActivityResult& result) {
    if (!result.isCancelled) saveWithCategory(category, std::get<KeyboardResult>(result.data).text);
  });
}

void ExpenseEntryActivity::saveWithCategory(std::string_view category, const std::string& note) {
  const int64_t now = FocusService::now();
  const tasks::DayContext ctx = localday::contextAt(now);
  if (mode == Mode::EditCategory) {
    expenses::ExpenseLog::Edit change;
    change.category = std::string(category);  // EditCategory never shows the Note step
    finishWith(log.edit(ctx, editing, change));
    return;
  }
  const std::optional<int64_t> day = pendingDay;  // an absolute Day: log.add checks it against Today and refuses it
  const auto result =
      log.add(ctx, entry.value(), category, note, randomBits(), day, nullptr, selectedCurrency());
  // The first Expense of a Day ticks the Habits linked to Expenses.
  if (result == expenses::ExpenseLog::Result::Ok) habitlinker::onExpenseSaved(day.value_or(ctx.today));
  finishWith(result);
}

// "+ Add": the keyboard, then the new Category (or the one with that name) saves the Expense like a tap on its tile.
void ExpenseEntryActivity::addCategory() {
  if (step != Step::Category) return;
  if (categories.names().size() >= expenses::kMaxCategories) {
    showMessage(StrId::STR_EXPENSES_CATEGORY_CAP);
    return;
  }
  auto keyboard = makeUniqueNoThrow<KeyboardEntryActivity>(renderer, mappedInput, tr(STR_EXPENSES_NEW_CATEGORY),
                                                           std::string(), expenses::kMaxCategoryBytes, InputType::Text);
  if (!keyboard) {
    LOG_ERR("EXPE", "OOM: keyboard");
    showMessage(StrId::STR_EXPENSES_NO_MEMORY);
    return;
  }
  startActivityForResult(std::move(keyboard), [this](const ActivityResult& result) {
    if (!result.isCancelled) onCategoryNamed(std::get<KeyboardResult>(result.data).text);
  });
}

void ExpenseEntryActivity::onCategoryNamed(const std::string& text) {
  if (expenses::CategoryList::isBlank(text)) return;  // back to the grid quietly, the amount, note and Day are kept
  std::string chosen;
  expenses::CategoryList::Result result;
  {
    // The edit refills names(), which the render task reads: change it under the lock. The new tile is highlighted
    // and the old hit table dropped; the tile stays if the save below fails.
    RenderLock lock(*this);
    result = categories.addOrFind(FocusService::now(), randomBits(), text, chosen);
    closeRouting();
    const auto& names = categories.names();
    for (size_t i = 0; i < names.size(); ++i) {
      if (chosen == names[i].c_str()) highlight = static_cast<int>(i);
    }
    followHighlight();
  }
  if (result != expenses::CategoryList::Result::Ok) {
    showCategoryResult(result);
    return;
  }
  saveWithCategory(chosen, pendingNote);
}

// Long-press on a tile: Rename / Remove. Other is locked and opens nothing.
void ExpenseEntryActivity::openCategoryMenu(int index) {
  const auto& names = categories.names();
  const auto& ids = categories.ids();
  if (step != Step::Category || index < 0 || index >= static_cast<int>(names.size())) return;
  if (categories.isOther(static_cast<size_t>(index))) {
    showMessage(StrId::STR_EXPENSES_OTHER_LOCKED);
    return;
  }
  const std::string name = names[index].c_str();
  const std::string id = ids[index].c_str();
  {
    RenderLock lock(*this);
    highlight = index;  // the pressed tile is the target, also after a touch long-press
  }
  const std::string rename = tr(STR_EXPENSES_RENAME);
  const std::string remove = tr(STR_EXPENSES_REMOVE);
  const char* options[] = {rename.c_str(), remove.c_str()};
  optionPopup.show(name.c_str(), options, 2, 0, [this, id, name, index](int choice) {
    if (choice == 0) {
      askRename(id, name);
    } else {
      askRemove(id, name, index);
    }
  });
  requestUpdate();
}

void ExpenseEntryActivity::askRename(const std::string& id, const std::string& name) {
  auto keyboard = makeUniqueNoThrow<KeyboardEntryActivity>(renderer, mappedInput, tr(STR_EXPENSES_RENAME), name,
                                                           expenses::kMaxCategoryBytes, InputType::Text);
  if (!keyboard) {
    LOG_ERR("EXPE", "OOM: keyboard");
    showMessage(StrId::STR_EXPENSES_NO_MEMORY);
    return;
  }
  startActivityForResult(std::move(keyboard), [this, id, name](const ActivityResult& result) {
    if (!result.isCancelled) onRenamed(id, name, std::get<KeyboardResult>(result.data).text);
  });
}

void ExpenseEntryActivity::onRenamed(const std::string& id, const std::string& oldName, const std::string& text) {
  if (expenses::CategoryList::isBlank(text) || text == oldName) return;  // nothing changes; the grid stays as it was
  expenses::CategoryList::Result result;
  {
    // Under the lock (see onCategoryNamed). Same place in the list, new label: the highlight stays on that tile.
    RenderLock lock(*this);
    result = categories.rename(FocusService::now(), id, text);
    closeRouting();
    const auto& ids = categories.ids();
    for (size_t i = 0; i < ids.size(); ++i) {
      if (id == ids[i].c_str()) highlight = static_cast<int>(i);
    }
    followHighlight();
  }
  if (result != expenses::CategoryList::Result::Ok) {
    showCategoryResult(result);
    return;
  }
  afterCategoryEdit();
}

void ExpenseEntryActivity::askRemove(const std::string& id, const std::string& name, int index) {
  char message[96];
  snprintf(message, sizeof(message), tr(STR_EXPENSES_REMOVE_ASK), name.c_str());
  const std::string remove = tr(STR_EXPENSES_REMOVE);
  const std::string cancel = tr(STR_CANCEL);
  const char* options[] = {remove.c_str(), cancel.c_str()};
  optionPopup.showMessage("", message, options, 2, 1, [this, id, index](int choice) {
    if (choice == 0) removeCategory(id, index);
  });
  requestUpdate();
}

void ExpenseEntryActivity::removeCategory(const std::string& id, int index) {
  expenses::CategoryList::Result result;
  {
    // Under the lock (see onCategoryNamed). The next tile takes its place; at the end the highlight steps back.
    RenderLock lock(*this);
    result = categories.remove(FocusService::now(), id);
    closeRouting();
    const int tiles = static_cast<int>(categories.names().size());
    highlight = std::clamp(index, 0, std::max(tiles - 1, 0));
    followHighlight();
  }
  if (result != expenses::CategoryList::Result::Ok) {
    showCategoryResult(result);
    return;
  }
  afterCategoryEdit();
}

// The edit is saved, but a refill out of PSRAM leaves names() empty (it always holds Other otherwise): say so rather
// than show a blank grid. Back to the pad, then Next, reports the list as unreadable.
void ExpenseEntryActivity::afterCategoryEdit() {
  if (categories.names().empty()) {
    showMessage(StrId::STR_EXPENSES_NO_MEMORY);
    return;
  }
  requestUpdate();
}

StrId ExpenseEntryActivity::messageFor(expenses::CategoryList::Result result) {
  using Result = expenses::CategoryList::Result;
  switch (result) {
    case Result::Ok:  // callers handle Ok first
    case Result::IoError:
      return StrId::STR_EXPENSES_CATEGORY_SAVE_FAILED;
    case Result::Duplicate:
      return StrId::STR_EXPENSES_CATEGORY_EXISTS;
    case Result::BadName:
      return StrId::STR_EXPENSES_CATEGORY_BAD_NAME;
    case Result::OtherLocked:
      return StrId::STR_EXPENSES_OTHER_LOCKED;
    case Result::NotFound:
      return StrId::STR_EXPENSES_CATEGORY_NOT_FOUND;
    case Result::NoClock:
      return StrId::STR_TASKS_SET_CLOCK_FIRST;
    case Result::OutOfMemory:
      return StrId::STR_EXPENSES_NO_MEMORY;
    case Result::Cap:
      return StrId::STR_EXPENSES_CATEGORY_CAP;
    case Result::BadOrder:
    case Result::NewerSchema:
    case Result::TooLarge:
      return StrId::STR_EXPENSES_CATEGORY_UNSUPPORTED;
  }
  return StrId::STR_EXPENSES_CATEGORY_SAVE_FAILED;
}

void ExpenseEntryActivity::showCategoryResult(expenses::CategoryList::Result result) {
  if (result != expenses::CategoryList::Result::Ok) showMessage(messageFor(result));
}

void ExpenseEntryActivity::finishWith(expenses::ExpenseLog::Result result) {
  using Result = expenses::ExpenseLog::Result;
  switch (result) {
    case Result::Ok:
      setResult(IntervalResult{1});
      finish();  // nothing below may touch this activity
      return;
    case Result::NoClock:
      showMessage(StrId::STR_TASKS_SET_CLOCK_FIRST);
      return;
    case Result::OutOfMemory:
      showMessage(StrId::STR_EXPENSES_NO_MEMORY);
      return;
    case Result::BadDay:
      showMessage(StrId::STR_EXPENSES_BAD_DAY);
      return;
    case Result::BadAmount:
    case Result::BadCurrency:
    case Result::BadCategory:
    case Result::NotFound:
    case Result::NewerSchema:
    case Result::TooLarge:
    case Result::IoError:
      showMessage(StrId::STR_EXPENSES_SAVE_FAILED);
      return;
  }
}

// "More": the note (keyboard, 80 bytes) and the Day, both kept until a Category tap saves.
void ExpenseEntryActivity::openMore() {
  const std::string note = tr(STR_EXPENSES_NOTE);
  const std::string day = tr(STR_EXPENSES_DAY);
  const char* options[] = {note.c_str(), day.c_str()};
  optionPopup.show(tr(STR_EXPENSES_MORE), options, 2, 0, [this](int choice) {
    if (choice == 0) {
      askNote();
      return;
    }
    askExpenseDay(*this, renderer, mappedInput, optionPopup, [this](uint32_t daysBack) {
      // Kept as a Day, not as an offset, so a save after midnight does not slide it.
      const int64_t now = FocusService::now();
      const tasks::DayContext ctx = localday::contextAt(now);
      if (ctx.valid) pendingDay = ctx.today - static_cast<int64_t>(daysBack);
    });
  });
  requestUpdate();
}

void ExpenseEntryActivity::askNote() {
  auto keyboard = makeUniqueNoThrow<KeyboardEntryActivity>(renderer, mappedInput, tr(STR_EXPENSES_NOTE), pendingNote,
                                                           expenses::kMaxNoteBytes, InputType::Text);
  if (!keyboard) {
    LOG_ERR("EXPE", "OOM: keyboard");
    showMessage(StrId::STR_EXPENSES_NO_MEMORY);
    return;
  }
  startActivityForResult(std::move(keyboard), [this](const ActivityResult& result) {
    if (!result.isCancelled) pendingNote = std::get<KeyboardResult>(result.data).text;
  });
}

void ExpenseEntryActivity::showMessage(StrId message) {
  showExpenseMessage(optionPopup, message);
  requestUpdate();
}

void ExpenseEntryActivity::loop() {
  if (optionPopup.handleInput(mappedInput, [this] { requestUpdate(); })) return;
  auto touch = routeTouch(mappedInput, /*withLongPress=*/true);
  if (touch.routed && !touch && touch.snap.longPress) {
    // Only the tiles take a long-press; the footer's buttons can't opt in, so a hold anywhere else acts as a tap.
    fui::InputSnapshot tap = touch.snap;
    tap.longPress = false;
    touch.event = route(tap);
  }
  if (touch.routed) {
    if (highlightShown && mappedInput.hasTouch()) {
      RenderLock lock(*this);
      highlightShown = false;  // a tap hides the button highlight again
      requestUpdate();
    }
    if (app.invalidated()) requestUpdate();
    if (touch) return;
  }
#if FREEINK_CAP_TOUCH
  // Swipe left / right turns the Category page (a swipe from the left edge is Back, below).
  if (step == Step::Category && mappedInput.hasTouch() && categoryPage().paged) {
    const auto swipe = mappedInput.wasSwipe();
    if (swipe == MappedInputManager::SwipeDir::Left) {
      if (turnPage(1, /*wrap=*/false)) requestUpdate();
      return;
    }
    if (swipe == MappedInputManager::SwipeDir::Right && !mappedInput.wasBackGesture()) {
      if (turnPage(-1, /*wrap=*/false)) requestUpdate();
      return;
    }
  }
#endif
  if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    goBack();
    return;
  }
  // Holding Confirm on a tile opens its menu; wasLongPressed() also swallows the release that follows. Polled only
  // on a tile, so a hold on "More" / "+ Add" still acts on release.
  if (highlightShown && step == Step::Category && highlight >= 0 &&
      highlight < static_cast<int>(categories.names().size()) &&
      mappedInput.wasLongPressed(MappedInputManager::Button::Confirm, kHoldConfirmMs)) {
    openCategoryMenu(highlight);
    return;
  }
  if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
    if (highlightShown) {
      activateHighlight();
    } else {
      moveHighlight(0);  // shows the highlight, acts on nothing
    }
    return;
  }
  if (mappedInput.wasReleased(MappedInputManager::Button::Left)) {
    moveHighlight(-1);
  } else if (mappedInput.wasReleased(MappedInputManager::Button::Right)) {
    moveHighlight(1);
  } else if (mappedInput.wasReleased(MappedInputManager::Button::Up)) {
    moveHighlight(-kGridColumns);
  } else if (mappedInput.wasReleased(MappedInputManager::Button::Down)) {
    moveHighlight(kGridColumns);
  }
}

void ExpenseEntryActivity::buildScreen(UiScreen& screen) {
  screen.setContentMarginFromScreen(expenseContentInsets(renderer));
  screen.spacer(kReadoutHeight);  // the amount is drawn here by drawReadout()

  int count = 0;
  int rows = 0;
  if (step == Step::Amount) {
    const bool canNext = entry.canContinue();
    fui::State nextState = fui::StateNormal;
    if (highlightShown && highlight == kNextIndex) nextState |= fui::StateSelected;
    if (!canNext) nextState |= fui::StateDisabled;
    screen.button(tr(STR_EXPENSES_NEXT), ACTION_NEXT, 0, nextState, fui::LayoutAnchor::Bottom);
    count = kPadKeys;
    rows = kPadKeys / kGridColumns;
    for (int i = 0; i < count; ++i) {
      gridItems[i] = fui::TileGridItem{};
      gridItems[i].label = padLabel(i);
      gridItems[i].value = static_cast<int16_t>(padValue(i));
      if (highlightShown && highlight == i) gridItems[i].state = fui::StateSelected;
    }
  } else {
    const auto& names = categories.names();
    const int tiles = tileCount();
    const expenses::ExpensePage page = categoryPage();
    count = page.shown;
    uint8_t footerCount = 0;
    if (mode == Mode::Add) {
      footerActions[footerCount] = fui::FooterAction{};
      footerActions[footerCount].label = tr(STR_EXPENSES_MORE);
      footerActions[footerCount].action = ACTION_MORE;
      if (highlightShown && highlight == moreIndex()) footerActions[footerCount].state |= fui::StateSelected;
      ++footerCount;
    }
    footerActions[footerCount] = fui::FooterAction{};
    footerActions[footerCount].label = tr(STR_EXPENSES_ADD_BUTTON);
    footerActions[footerCount].action = ACTION_ADD_CATEGORY;
    if (highlightShown && highlight == addIndex()) footerActions[footerCount].state |= fui::StateSelected;
    ++footerCount;
    screen.footer(footerActions, footerCount, fui::LayoutAnchor::Bottom);  // halves of one row; alone, full width
    if (page.paged) {  // "< 1/2 >" stacks above the footer
      const int pages = expenses::pageCount(tiles, kTilesPerPage);
      const int current = page.first / kTilesPerPage;
      snprintf(pageLabel, sizeof(pageLabel), "%d/%d", current + 1, pages);
      pageActions[0] = fui::FooterAction{};
      pageActions[0].label = "<";
      pageActions[0].action = ACTION_PAGE;
      pageActions[0].value = -1;
      pageActions[0].enabled = current > 0;
      pageActions[1] = fui::FooterAction{};
      pageActions[1].label = pageLabel;  // passive: no action, plain text
      pageActions[2] = fui::FooterAction{};
      pageActions[2].label = ">";
      pageActions[2].action = ACTION_PAGE;
      pageActions[2].value = 1;
      pageActions[2].enabled = current + 1 < pages;
      screen.footer(pageActions, 3, fui::LayoutAnchor::Bottom);
    }
    // Every page is as tall as a full one, so the tiles do not change size from page to page.
    rows = (std::min(tiles, kTilesPerPage) + kGridColumns - 1) / kGridColumns;
    for (int i = 0; i < count; ++i) {
      const int tile = page.first + i;
      gridItems[i] = fui::TileGridItem{};
      gridItems[i].label = names[tile].c_str();
      gridItems[i].value = static_cast<int16_t>(tile);
      if (highlightShown && highlight == tile) gridItems[i].state = fui::StateSelected;
    }
  }
  if (count == 0 || rows == 0) return;

  const int room = screen.contentRect().height;
  const int tileHeight = std::clamp((room - (rows - 1) * kGridGap) / rows, 40, 120);
  gridProps = fui::TileGridProps{};
  gridProps.items = gridItems;
  gridProps.count = static_cast<uint16_t>(count);
  gridProps.action = step == Step::Amount ? ACTION_KEY : ACTION_CATEGORY;
  if (step == Step::Category) gridProps.inputMask = static_cast<uint16_t>(fui::InputTouch | fui::InputLongPress);
  gridProps.columns = kGridColumns;
  gridProps.gap = kGridGap;
  gridProps.tileHeight = static_cast<int16_t>(tileHeight);
  screen.tileGrid(gridProps);
}

void ExpenseEntryActivity::drawReadout() {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const Rect safe = UITheme::getInstance().getScreenSafeArea(renderer, true, false);
  const std::string text = entry.display();
  const int y = safe.y + metrics.topPadding + metrics.headerHeight +
                (kReadoutHeight - renderer.getLineHeight(NOTOSANS_18_FONT_ID)) / 2;
  renderer.drawCenteredText(NOTOSANS_18_FONT_ID, y, text.c_str(), true, EpdFontFamily::REGULAR);
}

void ExpenseEntryActivity::render(RenderLock&&) {
  if (optionPopup.processRender(renderer, mappedInput)) return;
  const auto& metrics = UITheme::getInstance().getMetrics();
  renderer.clearScreen();
  GUI.drawHeader(renderer, Rect{0, metrics.topPadding, renderer.getScreenWidth(), metrics.headerHeight},
                 step == Step::Amount ? tr(STR_EXPENSES_AMOUNT) : tr(STR_EXPENSES_CATEGORY));
  drawReadout();
  renderUi();
  const auto labels = mappedInput.mapLabels(tr(STR_BACK), tr(STR_SELECT), tr(STR_DIR_UP), tr(STR_DIR_DOWN));
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
  renderer.displayBuffer();
}
