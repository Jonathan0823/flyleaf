#pragma once

#include <I18n.h>

#include <cstdint>

#include "MappedInputManager.h"
#include "activities/Activity.h"
#include "components/UiAppHost.h"

class GfxRenderer;

// Pomodoro screen over the firmware-wide focus service. It only presents and
// commands the session; leaving the screen never touches the running timer.
class PomodoroActivity final : public Activity, private UiAppHost {
 public:
  explicit PomodoroActivity(GfxRenderer& renderer, MappedInputManager& mappedInput);

  void onEnter() override;
  void loop() override;
  void render(RenderLock&&) override;

 private:
  static void screenTrampoline(UiScreen& screen, void* user);
  static void onPrimaryEvent(const freeink::ui::ActionEvent& event, void* user);
  static void onSecondaryEvent(const freeink::ui::ActionEvent& event, void* user);
  static void onSkipEvent(const freeink::ui::ActionEvent& event, void* user);
  static void onWorkLengthEvent(const freeink::ui::ActionEvent& event, void* user);
  static void onBreakLengthEvent(const freeink::ui::ActionEvent& event, void* user);
  static void onSoundEvent(const freeink::ui::ActionEvent& event, void* user);
  void buildScreen(UiScreen& screen);

  // Confirm: start, pause, resume or start next (Cancel while confirming a stop).
  void primaryAction();
  // Stop button (touch): first tap asks, second tap stops.
  void secondaryAction();
  // Skip button (touch) or Right button: ends the current phase at once.
  void skipAction();
  int displayMinutes() const;
  // Settings take effect for the next phase started; they never touch a running one.
  void editWorkLength();
  void editBreakLength();
  void toggleSound();
  void editLength(const char* activityName, StrId titleId, int current, int minValue, int maxValue, bool work);
  void formatSettingLabels();

  char workLabel[32] = {};
  char breakLabel[32] = {};
  char soundLabel[32] = {};

  uint32_t lastRevision = 0;
  int lastMinutes = -1;
  bool confirmingStop = false;
};
