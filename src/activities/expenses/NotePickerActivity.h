#pragma once

#include <FreeInkUI.h>
#include <I18n.h>

#include <memory>
#include <optional>
#include <string>
#include <string_view>

#include "activities/Activity.h"
#include "components/OptionPopup.h"
#include "components/UiAppHost.h"
#include "expenses/ExpenseRules.h"

// Picking a note for an Expense without typing (#246, #247). Past notes show as tiles in 2 columns (each cut with "..."
// to fit), and a bottom row shares two buttons: the "none" button (default "Save without note"; the Day list and More
// pass "Clear note", or nullopt for no such button) and "Type...", which opens the keyboard seeded with `typedSeed`.
// One tap on a note, or on the "none" button, finishes with a KeyboardResult (the note; empty for none). Typing and
// confirming finishes with what was typed; cancelling the keyboard returns here. Back finishes cancelled. With buttons
// the highlight starts on the "none" button (else on "Type..."). Shared by the entry screen (the Note step and More),
// and the Day list's note editing; all start it with startActivityForResult. Allows auto-sleep.
class NotePickerActivity final : public Activity, private UiAppHost {
 public:
  static constexpr size_t kMaxNotes = expenses::kMaxRecentNotes;

  // `notes` beyond kMaxNotes are ignored. `title` is drawn in the header (the Category name).
  NotePickerActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, std::string_view title,
                     const expenses::RecentNotes& notes,
                     std::optional<StrId> noneLabel = StrId::STR_EXPENSES_SAVE_NO_NOTE,
                     std::string typedSeed = std::string());

  // The one place a picker is built: null (logged) when memory is short, for the caller to handle its own way.
  static std::unique_ptr<NotePickerActivity> create(GfxRenderer& renderer, MappedInputManager& mappedInput,
                                                    std::string_view title, const expenses::RecentNotes& notes,
                                                    std::optional<StrId> noneLabel = StrId::STR_EXPENSES_SAVE_NO_NOTE,
                                                    std::string typedSeed = std::string());

  bool allowsLongIdleSleep() const override { return true; }
  void closeTouchRouting() override { closeRouting(); }
  void onEnter() override;
  void loop() override;
  void render(RenderLock&&) override;

  // Button focus over `notes` tiles (2 columns) then the two footer stops (none, Type...): Left / Right (+-1) walk
  // every stop; Up / Down (+-2) move a row, from the last tile row to the footer button in the same column and back.
  // `footerStops` is 2 (none, Type...) or 1 (Type... only, when there is no none button).
  static int stepFocus(int notes, int current, int delta, int footerStops = 2);

 private:
  static constexpr freeink::ui::ActionId ACTION_NOTE = 1;
  static constexpr freeink::ui::ActionId ACTION_FOOTER = 2;
  static constexpr int kColumns = 2;
  static constexpr int kLabelBytes = 96;  // a note (kMaxNoteBytes) and its "..."
  static constexpr size_t kTitleBytes = 64;

  static void screenTrampoline(UiScreen& screen, void* user);
  static void onNoteEvent(const freeink::ui::ActionEvent& event, void* user);
  static void onFooterEvent(const freeink::ui::ActionEvent& event, void* user);

  void buildScreen(UiScreen& screen);
  int noteCount() const { return static_cast<int>(notes.size()); }
  bool hasNone() const { return noneLabel.has_value(); }
  int footerStops() const { return hasNone() ? 2 : 1; }
  int noneIndex() const { return hasNone() ? noteCount() : -1; }
  int typeIndex() const { return noteCount() + footerStops() - 1; }
  void moveHighlight(int delta);
  void activateHighlight();
  void choose(std::string_view text);
  void typeNote();

  char title[kTitleBytes] = {};  // fixed buffers: building the picker and repainting it allocate nothing
  expenses::RecentNotes notes;
  std::optional<StrId> noneLabel;
  std::string typedSeed;
  OptionPopup optionPopup;
  int highlight = 0;
  bool highlightShown = true;  // touch boards: hidden until a button press, as on the entry screen
  freeink::ui::FooterAction footerActions[2];
  // TileGridProps embeds a StyleSet, so keep it (and the items) off the render stack.
  freeink::ui::TileGridProps gridProps;
  freeink::ui::TileGridItem gridItems[kMaxNotes];
  char labels[kMaxNotes][kLabelBytes] = {};
};
