#include "NotePickerActivity.h"

#include <GfxRenderer.h>
#include <Logging.h>
#include <Memory.h>

#include <algorithm>
#include <cstdio>

#include "ExpenseDayChoice.h"
#include "MappedInputManager.h"
#include "activities/util/KeyboardEntryActivity.h"
#include "components/FlyleafStyle.h"
#include "components/UITheme.h"
#include "expenses/ExpenseRules.h"
#include "fontIds.h"

namespace fui = freeink::ui;

namespace {
constexpr int16_t kGap = 12;
constexpr int kTilePadding = 16;
constexpr int kTileFontId = UI_12_FONT_ID;
}  // namespace

NotePickerActivity::NotePickerActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, std::string_view title,
                                       std::vector<std::string> notes, std::optional<StrId> noneLabel,
                                       std::string typedSeed)
    : Activity("NotePicker", renderer, mappedInput),
      UiAppHost(renderer),
      notes(std::move(notes)),
      noneLabel(noneLabel),
      typedSeed(std::move(typedSeed)) {
  if (this->notes.size() > kMaxNotes) this->notes.resize(kMaxNotes);
  snprintf(this->title, sizeof(this->title), "%.*s", static_cast<int>(title.size()), title.data());
}

std::unique_ptr<NotePickerActivity> NotePickerActivity::create(GfxRenderer& renderer, MappedInputManager& mappedInput,
                                                               std::string_view title, std::vector<std::string> notes,
                                                               std::optional<StrId> noneLabel, std::string typedSeed) {
  auto picker = makeUniqueNoThrow<NotePickerActivity>(renderer, mappedInput, title, std::move(notes), noneLabel,
                                                      std::move(typedSeed));
  if (!picker) LOG_ERR("EXPE", "OOM: note picker");
  return picker;
}

int NotePickerActivity::stepFocus(const int notes, const int current, const int delta, const int footerStops) {
  const int total = notes + footerStops;
  if (delta == 1 || delta == -1) return std::clamp(current + delta, 0, total - 1);
  if (delta > 0) {
    if (current >= notes) return current;  // already on the bottom row
    const int below = current + kColumns;
    return below < notes ? below : std::min(notes + current % kColumns, total - 1);
  }
  if (current < notes) return current >= kColumns ? current - kColumns : current;
  int tile = notes - 1;  // the last tile in the footer button's column
  if (footerStops == 2 && tile >= 0 && tile % kColumns != current - notes) --tile;
  return tile >= 0 ? tile : current;
}

void NotePickerActivity::onEnter() {
  Activity::onEnter();
  highlight = hasNone() ? noneIndex() : typeIndex();
  highlightShown = !mappedInput.hasTouch();
  resetUi();
  app.on(ACTION_NOTE, &NotePickerActivity::onNoteEvent, this);
  app.on(ACTION_FOOTER, &NotePickerActivity::onFooterEvent, this);
  app.setScreen(&NotePickerActivity::screenTrampoline, this);
  requestUpdate();
}

void NotePickerActivity::screenTrampoline(UiScreen& screen, void* user) {
  static_cast<NotePickerActivity*>(user)->buildScreen(screen);
}

void NotePickerActivity::onNoteEvent(const fui::ActionEvent& event, void* user) {
  auto* self = static_cast<NotePickerActivity*>(user);
  self->app.clearTapFlash();
  if (event.value >= 0 && event.value < self->noteCount()) self->choose(self->notes[event.value]);
}

void NotePickerActivity::onFooterEvent(const fui::ActionEvent& event, void* user) {
  auto* self = static_cast<NotePickerActivity*>(user);
  self->app.clearTapFlash();
  if (event.value == 0) {
    self->choose(std::string());
  } else {
    self->typeNote();
  }
}

void NotePickerActivity::choose(const std::string& text) {
  setResult(KeyboardResult{text});
  finish();  // nothing below may touch this activity
}

void NotePickerActivity::typeNote() {
  auto keyboard = makeUniqueNoThrow<KeyboardEntryActivity>(renderer, mappedInput, tr(STR_EXPENSES_NOTE), typedSeed,
                                                           expenses::kMaxNoteBytes, InputType::Text);
  if (!keyboard) {
    LOG_ERR("EXPE", "OOM: keyboard");  // the picker stays; a tile or Save without note still works
    showExpenseMessage(optionPopup, StrId::STR_EXPENSES_NO_MEMORY);
    requestUpdate();
    return;
  }
  startActivityForResult(std::move(keyboard), [this](const ActivityResult& result) {
    if (!result.isCancelled) choose(std::get<KeyboardResult>(result.data).text);
  });
}

void NotePickerActivity::moveHighlight(const int delta) {
  {
    RenderLock lock(*this);
    if (highlightShown) highlight = stepFocus(noteCount(), highlight, delta, footerStops());
    highlightShown = true;  // the first press only shows where the highlight is
  }
  requestUpdate();
}

void NotePickerActivity::activateHighlight() {
  if (hasNone() && highlight == noneIndex()) {
    choose(std::string());
  } else if (highlight == typeIndex()) {
    typeNote();
  } else if (highlight >= 0 && highlight < noteCount()) {
    choose(notes[highlight]);
  }
}

void NotePickerActivity::loop() {
  if (optionPopup.handleInput(mappedInput, [this] { requestUpdate(); })) return;
  auto touch = routeTouch(mappedInput);
  if (touch.routed) {
    if (highlightShown && mappedInput.hasTouch()) {
      RenderLock lock(*this);
      highlightShown = false;  // a tap hides the button highlight again
      requestUpdate();
    }
    if (app.invalidated()) requestUpdate();
    if (touch) return;
  }
  if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    ActivityResult cancelled;
    cancelled.isCancelled = true;
    setResult(std::move(cancelled));
    finish();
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
    moveHighlight(-kColumns);
  } else if (mappedInput.wasReleased(MappedInputManager::Button::Down)) {
    moveHighlight(kColumns);
  }
}

void NotePickerActivity::buildScreen(UiScreen& screen) {
  screen.setContentMarginFromScreen(expenseContentInsets(renderer));
  int stops = 0;
  if (hasNone()) {
    footerActions[stops] = fui::FooterAction{};
    footerActions[stops].label = I18N.get(*noneLabel);
    footerActions[stops].action = ACTION_FOOTER;
    footerActions[stops].value = 0;
    if (highlightShown && highlight == noneIndex()) footerActions[stops].state |= fui::StateSelected;
    ++stops;
  }
  footerActions[stops] = fui::FooterAction{};
  footerActions[stops].label = tr(STR_EXPENSES_TYPE_NOTE);
  footerActions[stops].action = ACTION_FOOTER;
  footerActions[stops].value = 1;
  if (highlightShown && highlight == typeIndex()) footerActions[stops].state |= fui::StateSelected;
  ++stops;
  screen.footer(footerActions, stops, fui::LayoutAnchor::Bottom);

  const int count = noteCount();
  if (count == 0) return;
  const fui::Rect room = screen.contentRect();
  const int rows = (count + kColumns - 1) / kColumns;
  const int tileWidth = (room.width - kGap * (kColumns - 1)) / kColumns;
  const int tileHeight = std::clamp((room.height - (rows - 1) * kGap) / rows, 40, 120);
  for (int i = 0; i < count; ++i) {
    flyleafstyle::fitInto(renderer, kTileFontId, EpdFontFamily::REGULAR, notes[i].c_str(),
                          std::max(tileWidth - 2 * kTilePadding, 1), labels[i], sizeof(labels[i]));
    gridItems[i] = fui::TileGridItem{};
    gridItems[i].label = labels[i];
    gridItems[i].value = static_cast<int16_t>(i);
    if (highlightShown && highlight == i) gridItems[i].state = fui::StateSelected;
  }
  gridProps = fui::TileGridProps{};
  gridProps.items = gridItems;
  gridProps.count = static_cast<uint16_t>(count);
  gridProps.action = ACTION_NOTE;
  gridProps.columns = kColumns;
  gridProps.gap = kGap;
  gridProps.tileHeight = static_cast<int16_t>(tileHeight);
  screen.tileGrid(gridProps);
}

void NotePickerActivity::render(RenderLock&&) {
  if (optionPopup.processRender(renderer, mappedInput)) return;
  const auto& metrics = UITheme::getInstance().getMetrics();
  renderer.clearScreen();
  GUI.drawHeader(renderer, Rect{0, metrics.topPadding, renderer.getScreenWidth(), metrics.headerHeight}, title);
  renderUi();
  const auto hints = mappedInput.mapLabels(tr(STR_BACK), tr(STR_SELECT), tr(STR_DIR_UP), tr(STR_DIR_DOWN));
  GUI.drawButtonHints(renderer, hints.btn1, hints.btn2, hints.btn3, hints.btn4);
  renderer.displayBuffer();
}
