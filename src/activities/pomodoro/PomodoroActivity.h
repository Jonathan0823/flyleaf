#pragma once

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
  void buildScreen(UiScreen& screen);

  // Confirm: start, pause, resume or start next (Cancel while confirming a stop).
  void primaryAction();
  // Stop button (touch): first tap asks, second tap stops.
  void secondaryAction();
  // Skip button (touch) or Right button: ends the current phase at once.
  void skipAction();
  int displayMinutes() const;

  uint32_t lastRevision = 0;
  int lastMinutes = -1;
  bool confirmingStop = false;
};
