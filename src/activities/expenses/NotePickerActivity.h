#pragma once

#include <FreeInkUI.h>
#include <I18n.h>

#include <string>
#include <vector>

#include "activities/Activity.h"
#include "components/UiAppHost.h"

// Picking a note for an Expense without typing (#246). Past notes show as tiles in 2 columns (each cut with "..." to
// fit), and a bottom row shares two buttons: the "none" button (default "Save without note"; the Day list passes
// "Clear note") and "Type...", which opens the keyboard seeded with `typedSeed`. One tap on a note, or on the "none"
// button, finishes with a KeyboardResult (the note; empty for none). Typing and confirming finishes with what was
// typed; cancelling the keyboard returns here. Back finishes cancelled. With buttons the highlight starts on the
// "none" button. Reusable: the entry screen's Note step and, later, the Day list's note editing both start it with
// startActivityForResult. Allows auto-sleep.
class NotePickerActivity final : public Activity, private UiAppHost {
 public:
  static constexpr size_t kMaxNotes = 8;

  // `notes` beyond kMaxNotes are ignored. `title` is drawn in the header (the Category name).
  NotePickerActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, std::string title,
                     std::vector<std::string> notes, StrId noneLabel = StrId::STR_EXPENSES_SAVE_NO_NOTE,
                     std::string typedSeed = std::string());

  bool allowsLongIdleSleep() const override { return true; }
  void closeTouchRouting() override { closeRouting(); }
  void onEnter() override;
  void loop() override;
  void render(RenderLock&&) override;

  // Button focus over `notes` tiles (2 columns) then the two footer stops (none, Type...): Left / Right (+-1) walk
  // every stop; Up / Down (+-2) move a row, from the last tile row to the footer button in the same column and back.
  static int stepFocus(int notes, int current, int delta);

 private:
  static constexpr freeink::ui::ActionId ACTION_NOTE = 1;
  static constexpr freeink::ui::ActionId ACTION_FOOTER = 2;
  static constexpr int kColumns = 2;
  static constexpr int kLabelBytes = 96;

  static void screenTrampoline(UiScreen& screen, void* user);
  static void onNoteEvent(const freeink::ui::ActionEvent& event, void* user);
  static void onFooterEvent(const freeink::ui::ActionEvent& event, void* user);

  void buildScreen(UiScreen& screen);
  int noteCount() const { return static_cast<int>(notes.size()); }
  int noneIndex() const { return noteCount(); }
  int typeIndex() const { return noteCount() + 1; }
  void moveHighlight(int delta);
  void activateHighlight();
  void choose(const std::string& text);
  void typeNote();

  std::string title;
  std::vector<std::string> notes;
  StrId noneLabel;
  std::string typedSeed;
  int highlight = 0;
  bool highlightShown = true;  // touch boards: hidden until a button press, as on the entry screen
  freeink::ui::FooterAction footerActions[2];
  // TileGridProps embeds a StyleSet, so keep it (and the items) off the render stack.
  freeink::ui::TileGridProps gridProps;
  freeink::ui::TileGridItem gridItems[kMaxNotes];
  std::string labels[kMaxNotes];
};
