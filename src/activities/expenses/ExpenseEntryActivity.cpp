#include "ExpenseEntryActivity.h"

#include <GfxRenderer.h>
#include <I18n.h>
#include <Logging.h>
#include <Memory.h>
#include <esp_random.h>

#include <algorithm>
#include <string>

#include "ExpenseDayChoice.h"
#include "MappedInputManager.h"
#include "activities/util/KeyboardEntryActivity.h"
#include "components/UITheme.h"
#include "focus/FocusService.h"
#include "habits/HabitLinker.h"
#include "fontIds.h"
#include "records/SdRecordIo.h"
#include "tasks/TaskRules.h"
#include "util/LocalUtcOffset.h"

namespace fui = freeink::ui;

namespace {
constexpr int kReadoutHeight = 84;
constexpr int16_t kGridGap = 12;
constexpr int kGridColumns = 3;
constexpr const char* kPadLabels[] = {"1", "2", "3", "4", "5", "6", "7", "8", "9", "000", "0", "<"};
constexpr int kPadValues[] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 100, 0, 101};

uint32_t randomBits() { return esp_random() & 0x3FFFFFFFu; }
}  // namespace

ExpenseEntryActivity::ExpenseEntryActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, Mode mode,
                                         const expenses::Expense* editing)
    : Activity("ExpenseEntry", renderer, mappedInput),
      UiAppHost(renderer),
      mode(mode),
      categories(records::SdRecordIo::instance()),
      log(records::SdRecordIo::instance()) {
  if (editing) this->editing = *editing;
}

void ExpenseEntryActivity::onEnter() {
  Activity::onEnter();
  step = mode == Mode::EditCategory ? Step::Category : Step::Amount;
  entry = expenses::AmountEntry{};
  if (mode != Mode::Add) {
    for (const char c : std::to_string(editing.amount)) entry.digit(c - '0');  // start from the saved amount
  }
  highlight = 0;
  categoriesLoaded = categories.load(FocusService::now(), randomBits());
  resetUi();
  app.on(ACTION_KEY, &ExpenseEntryActivity::onKeyEvent, this);
  app.on(ACTION_NEXT, &ExpenseEntryActivity::onNextEvent, this);
  app.on(ACTION_CATEGORY, &ExpenseEntryActivity::onCategoryEvent, this);
  app.on(ACTION_MORE, &ExpenseEntryActivity::onMoreEvent, this);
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
  self->pickCategory(event.value);
}

void ExpenseEntryActivity::onMoreEvent(const fui::ActionEvent&, void* user) {
  auto* self = static_cast<ExpenseEntryActivity*>(user);
  self->app.clearTapFlash();
  self->openMore();
}

int ExpenseEntryActivity::stepCount() const {
  if (step == Step::Amount) return kPadKeys + 1;
  return static_cast<int>(categories.names().size()) + (showsMore() ? 1 : 0);
}

void ExpenseEntryActivity::moveHighlight(int delta) {
  const int count = stepCount();
  if (count <= 0) return;
  {
    RenderLock lock(*this);
    highlight = std::clamp(highlight + delta, 0, count - 1);
  }
  requestUpdate();
}

void ExpenseEntryActivity::activateHighlight() {
  if (step == Step::Amount) {
    if (highlight == kNextIndex) {
      goNext();
    } else if (highlight >= 0 && highlight < kPadKeys) {
      pressKey(kPadValues[highlight]);
    }
    return;
  }
  if (showsMore() && highlight == moreIndex()) {
    openMore();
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
    } else if (value == kKeyDelete) {
      entry.backspace();
    } else {
      entry.digit(value);
    }
  }
  requestUpdate();
}

void ExpenseEntryActivity::goNext() {
  if (step != Step::Amount || !entry.canContinue()) return;
  if (mode == Mode::EditAmount) {
    const int64_t now = FocusService::now();
    expenses::ExpenseLog::Edit change;
    change.amount = entry.value();
    finishWith(log.edit(tasks::makeDayContext(now, localUtcOffsetSeconds(now)), editing, change));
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
  const int64_t now = FocusService::now();
  const tasks::DayContext ctx = tasks::makeDayContext(now, localUtcOffsetSeconds(now));
  const std::string_view category(names[index].data(), names[index].size());
  if (mode == Mode::EditCategory) {
    expenses::ExpenseLog::Edit change;
    change.category = std::string(category);
    finishWith(log.edit(ctx, editing, change));
    return;
  }
  std::optional<int64_t> day;
  if (pendingDay) day = ctx.valid ? std::optional<int64_t>(ctx.today - *pendingDay) : std::nullopt;
  const auto result = log.add(ctx, entry.value(), category, pendingNote, randomBits(), day);
  // The first Expense of a Day ticks the Habits linked to Expenses.
  if (result == expenses::ExpenseLog::Result::Ok) habitlinker::onExpenseSaved(day.value_or(ctx.today));
  finishWith(result);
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
    askExpenseDay(*this, renderer, mappedInput, optionPopup, [this](uint32_t daysBack) { pendingDay = daysBack; });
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
  const std::string ok = tr(STR_OK_BUTTON);
  const char* options[] = {ok.c_str()};
  optionPopup.showMessage("", I18N.get(message), options, 1, 0, [](int) {});  // the popup copies the text
  requestUpdate();
}

void ExpenseEntryActivity::loop() {
  if (optionPopup.handleInput(mappedInput, [this] { requestUpdate(); })) return;
  const auto touch = routeTouch(mappedInput);
  if (touch.routed) {
    if (app.invalidated()) requestUpdate();
    if (touch) return;
  }
  if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    goBack();
    return;
  }
  if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
    activateHighlight();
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
  const auto& metrics = UITheme::getInstance().getMetrics();
  const Rect safe = UITheme::getInstance().getScreenSafeArea(renderer, true, false);
  screen.setContentMarginFromScreen(
      fui::Insets{static_cast<int16_t>(safe.y + metrics.topPadding + metrics.headerHeight),
                  static_cast<int16_t>(renderer.getScreenWidth() - (safe.x + safe.width)),
                  static_cast<int16_t>(renderer.getScreenHeight() - (safe.y + safe.height) + metrics.buttonHintsHeight),
                  static_cast<int16_t>(safe.x)});
  screen.spacer(kReadoutHeight);  // the amount is drawn here by drawReadout()

  int count = 0;
  int rows = 0;
  if (step == Step::Amount) {
    const bool canNext = entry.canContinue();
    fui::State nextState = fui::StateNormal;
    if (highlight == kNextIndex) nextState |= fui::StateSelected;
    if (!canNext) nextState |= fui::StateDisabled;
    screen.button(tr(STR_EXPENSES_NEXT), ACTION_NEXT, 0, nextState, fui::LayoutAnchor::Bottom);
    count = kPadKeys;
    rows = kPadKeys / kGridColumns;
    for (int i = 0; i < count; ++i) {
      gridItems[i] = fui::TileGridItem{};
      gridItems[i].label = kPadLabels[i];
      gridItems[i].value = static_cast<int16_t>(kPadValues[i]);
      if (highlight == i) gridItems[i].state = fui::StateSelected;
    }
  } else {
    const auto& names = categories.names();
    count = static_cast<int>(std::min(names.size(), expenses::kMaxCategories));
    if (mode == Mode::Add) {
      fui::State moreState = fui::StateNormal;
      if (highlight == moreIndex()) moreState |= fui::StateSelected;
      screen.button(tr(STR_EXPENSES_MORE), ACTION_MORE, 0, moreState, fui::LayoutAnchor::Bottom);
    }
    rows = (count + kGridColumns - 1) / kGridColumns;
    for (int i = 0; i < count; ++i) {
      gridItems[i] = fui::TileGridItem{};
      gridItems[i].label = names[i].c_str();
      gridItems[i].value = static_cast<int16_t>(i);
      if (highlight == i) gridItems[i].state = fui::StateSelected;
    }
  }
  if (count == 0 || rows == 0) return;

  const int room = screen.contentRect().height;
  const int tileHeight = std::clamp((room - (rows - 1) * kGridGap) / rows, 40, 120);
  gridProps = fui::TileGridProps{};
  gridProps.items = gridItems;
  gridProps.count = static_cast<uint16_t>(count);
  gridProps.action = step == Step::Amount ? ACTION_KEY : ACTION_CATEGORY;
  gridProps.columns = kGridColumns;
  gridProps.gap = kGridGap;
  gridProps.tileHeight = static_cast<int16_t>(tileHeight);
  screen.tileGrid(gridProps);
}

void ExpenseEntryActivity::drawReadout() {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const Rect safe = UITheme::getInstance().getScreenSafeArea(renderer, true, false);
  const std::string text = entry.display();
  const int y = safe.y + metrics.topPadding + metrics.headerHeight + (kReadoutHeight - renderer.getLineHeight(NOTOSANS_18_FONT_ID)) / 2;
  renderer.drawCenteredText(NOTOSANS_18_FONT_ID, y, text.c_str(), true, EpdFontFamily::BOLD);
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
