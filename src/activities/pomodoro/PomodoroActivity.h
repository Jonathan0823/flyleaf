#pragma once

#include <I18n.h>

#include <cstdint>
#include <memory>

#include "MappedInputManager.h"
#include "activities/Activity.h"
#include "components/OptionPopup.h"
#include "components/UiAppHost.h"
#include "focus/FocusSession.h"

class GfxRenderer;
class IntervalSelectionActivity;

// Pomodoro screen over the firmware-wide focus service. It only presents and
// commands the session; leaving the screen never touches the running timer.
class PomodoroActivity final : public Activity, private UiAppHost {
 public:
  void closeTouchRouting() override { closeRouting(); }
  explicit PomodoroActivity(GfxRenderer& renderer, MappedInputManager& mappedInput);

  void onEnter() override;
  void loop() override;
  void render(RenderLock&&) override;
  bool allowsLongIdleSleep() const override { return true; }

 private:
  static void screenTrampoline(UiScreen& screen, void* user);
  // One trampoline for every button: clears the tap flash, then runs the bound action.
  template <void (PomodoroActivity::*Action)()>
  static void onActionEvent(const freeink::ui::ActionEvent&, void* user) {
    auto* self = static_cast<PomodoroActivity*>(user);
    self->app.clearTapFlash();
    (self->*Action)();
  }
  void buildScreen(UiScreen& screen);

  // Confirm: start, pause, resume or start next (Cancel while confirming a stop).
  void primaryAction();
  // Stop button (touch): first tap asks, second tap stops.
  void secondaryAction();
  // Skip button (touch) or Right button: ends the current phase at once.
  void skipAction();
  int displayMinutes() const;
  const char* primaryLabel(const FocusSession& session) const;
  static bool canSkip(const FocusSession& session);
  // Settings take effect for the next phase started; they never touch a running one.
  void editWorkLength();
  void editBreakLength();
  // Opens the repeat slider: 0 turns sound off, 1-10 repeats the cue; confirming plays a preview.
  void editSound();
  // Opens the Preset popup; picking one selects it, backing out changes nothing.
  void editPreset();
  // Add flow from the Preset popup: Work slider, then Break slider, then add (or select the duplicate).
  void addPreset();
  // Delete row of the Preset popup: confirm, then remove the selected Preset.
  void confirmDeletePreset();
  void addPresetBreak(uint32_t workMinutes);
  // Null (after logging, and a redraw) when out of memory.
  std::unique_ptr<IntervalSelectionActivity> makeLengthSelector(const char* activityName, StrId titleId, int current,
                                                                int maxValue);
  // A one-button message over the popup layer.
  void showNotice(StrId messageId);
  void editLength(const char* activityName, StrId titleId, int current, int maxValue, bool work);
  void formatSettingLabels();
  // Clears the screen and draws the header and body, without button hints or a display refresh.
  void renderBase();
  // Touch: the settings line was tapped; lists Preset, Work, Break and Sound, and opens the picked editor.
  void openSettings();

  // Intent before a work phase, Outcome after it (#60). Both are optional: Start alone is one tap.
  bool hasContextAction() const;
  const char* contextLabel() const;
  void contextAction();
  void openIntentPicker();
  void showOutcomePopup();
  void askMarkTaskDone(const std::string& taskId, const std::string& title);

  // Set only by formatSettingLabels(): the values (settings popup rows) and the labels built from them.
  char presetValue[24] = {};
  char workValue[24] = {};
  char breakValue[24] = {};
  char soundValue[24] = {};
  char workLabel[32] = {};
  char breakLabel[32] = {};
  char soundLabel[32] = {};
  char settingsLineText[112] = {};
  char settingsShortText[64] = {};
  // Settings popup rows (Preset, Work, Break, Sound), kept off the stack.
  static constexpr int kSettingRows = 4;
  char settingRows[kSettingRows][64] = {};
  // Screen text lives here, not on the render task's small stack.
  char phaseText[32] = {};
  char bigText[48] = {};
  char statusText[64] = {};
  char clockText[16] = {};
  char completedText[32] = {};
  char lengthHintText[64] = {};
  char intentLineText[96] = {};

  OptionPopup optionPopup;
  bool outcomePrompted = false;  // the Outcome popup opened itself once for the current Session

  uint32_t lastRevision = 0;
  int lastMinutes = -1;
  bool confirmingStop = false;
  bool clockMissing = false;  // the last start failed because the clock is unset
};