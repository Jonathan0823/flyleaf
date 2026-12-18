#include "NotePickerActivity.h"

#include <GfxRenderer.h>
#include <Logging.h>
#include <Memory.h>

#include <algorithm>

#include "ExpenseDayChoice.h"
#include "MappedInputManager.h"
#include "activities/util/KeyboardEntryActivity.h"
#include "components/UITheme.h"
#include "expenses/ExpenseRules.h"
#include "fontIds.h"

namespace fui = freeink::ui;

namespace {
constexpr int16_t kGap = 12;
constexpr int kTilePadding = 16;
constexpr int kTileFontId = UI_12_FONT_ID;
}  // namespace

NotePickerActivity::NotePickerActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, std::string title,
                                       std::vector<std::string> notes, StrId noneLabel, std::string typedSeed)
    : Activity("NotePicker", renderer, mappedInput),
      UiAppHost(renderer),
      title(std::move(title)),
      notes(std::move(notes)),
      noneLabel(noneLabel),
      typedSeed(std::move(typedSeed)) {
  if (this->notes.size() > kMaxNotes) this->notes.resize(kMaxNotes);
}

int NotePickerActivity::stepFocus(const int notes, const int current, const int delta) {
  const int total = notes + 2;
  if (delta == 1 || delta == -1) return std::clamp(current + delta, 0, total - 1);
  if (delta > 0) {
    if (current >= notes) return current;  // already on the bottom row
    const int below = current + kColumns;
    return below < notes ? below : notes + current % kColumns;
  }
  if (current < notes) return current >= kColumns ? current - kColumns : current;
  int tile = notes - 1;  // the last tile in the footer button's column
  if (tile >= 0 && tile % kColumns != current - notes) --tile;
  return tile >= 0 ? tile : current;
}

void NotePickerActivity::onEnter() {
  Activity::onEnter();
  highlight = noneIndex();
  highlightShown = !mappedInput.hasTouch();
  for (auto& label : labels) label.reserve(kLabelBytes);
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
    return;
  }
  startActivityForResult(std::move(keyboard), [this](const ActivityResult& result) {
    if (!result.isCancelled) choose(std::get<KeyboardResult>(result.data).text);
  });
}

void NotePickerActivity::moveHighlight(const int delta) {
  {
    RenderLock lock(*this);
    if (highlightShown) highlight = stepFocus(noteCount(), highlight, delta);
    highlightShown = true;  // the first press only shows where the highlight is
  }
  requestUpdate();
}

void NotePickerActivity::activateHighlight() {
  if (highlight == noneIndex()) {
    choose(std::string());
  } else if (highlight == typeIndex()) {
    typeNote();
  } else if (highlight >= 0 && highlight < noteCount()) {
    choose(notes[highlight]);
  }
}

void NotePickerActivity::loop() {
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
  footerActions[0] = fui::FooterAction{};
  footerActions[0].label = I18N.get(noneLabel);
  footerActions[0].action = ACTION_FOOTER;
  footerActions[0].value = 0;
  if (highlightShown && highlight == noneIndex()) footerActions[0].state |= fui::StateSelected;
  footerActions[1] = fui::FooterAction{};
  footerActions[1].label = tr(STR_EXPENSES_TYPE_NOTE);
  footerActions[1].action = ACTION_FOOTER;
  footerActions[1].value = 1;
  if (highlightShown && highlight == typeIndex()) footerActions[1].state |= fui::StateSelected;
  screen.footer(footerActions, 2, fui::LayoutAnchor::Bottom);

  const int count = noteCount();
  if (count == 0) return;
  const fui::Rect room = screen.contentRect();
  const int rows = (count + kColumns - 1) / kColumns;
  const int tileWidth = (room.width - kGap * (kColumns - 1)) / kColumns;
  const int tileHeight = std::clamp((room.height - (rows - 1) * kGap) / rows, 40, 120);
  for (int i = 0; i < count; ++i) {
    labels[i] = renderer.truncatedText(kTileFontId, notes[i].c_str(), std::max(tileWidth - 2 * kTilePadding, 1));
    gridItems[i] = fui::TileGridItem{};
    gridItems[i].label = labels[i].c_str();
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
  const auto& metrics = UITheme::getInstance().getMetrics();
  renderer.clearScreen();
  GUI.drawHeader(renderer, Rect{0, metrics.topPadding, renderer.getScreenWidth(), metrics.headerHeight},
                 title.c_str());
  renderUi();
  const auto hints = mappedInput.mapLabels(tr(STR_BACK), tr(STR_SELECT), tr(STR_DIR_UP), tr(STR_DIR_DOWN));
  GUI.drawButtonHints(renderer, hints.btn1, hints.btn2, hints.btn3, hints.btn4);
  renderer.displayBuffer();
}
