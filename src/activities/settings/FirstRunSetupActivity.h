#pragma once

#include "activities/Activity.h"

// First-run setup host: owns no UI. Opens each setup step (a picker) with
// startActivityForResult() and goes Home when the last step finishes or any
// step is cancelled (Back). Settings are saved on every way out (onExit), so a
// settings file exists after setup even if nothing changed.
//
// To add a step, append a factory to kSteps in FirstRunSetupActivity.cpp. The
// step's activity must set ActivityResult::isCancelled on Back.
class FirstRunSetupActivity final : public Activity {
 public:
  explicit FirstRunSetupActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : Activity("FirstRunSetup", renderer, mappedInput) {}

  void onEnter() override;
  void onExit() override;
  bool allowsLongIdleSleep() const override { return true; }

 private:
  // Opens step `stepIndex`, or goes Home when it is past the last step.
  void startStep(int stepIndex);

  void onStepResult(int stepIndex, const ActivityResult& stepResult);
};
