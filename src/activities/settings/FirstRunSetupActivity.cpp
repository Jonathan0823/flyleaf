#include "FirstRunSetupActivity.h"

#include <Logging.h>
#include <Memory.h>

#include <iterator>

#include "CrossPointSettings.h"
#include "CurrencyPickerActivity.h"
#include "LanguageSelectActivity.h"
#include "TimezonePickerActivity.h"
#include "WeekStartPickerActivity.h"

namespace {

using StepFactory = std::unique_ptr<Activity> (*)(GfxRenderer&, MappedInputManager&);

template <typename T>
std::unique_ptr<Activity> makeStep(GfxRenderer& renderer, MappedInputManager& mappedInput) {
  return makeUniqueNoThrow<T>(renderer, mappedInput);
}

// Setup steps in order. Append new steps here.
constexpr StepFactory kSteps[] = {
    &makeStep<LanguageSelectActivity>,
    &makeStep<TimezonePickerActivity>,
    &makeStep<CurrencyPickerActivity>,
    &makeStep<WeekStartPickerActivity>,
};
constexpr int kStepCount = static_cast<int>(std::size(kSteps));

}  // namespace

void FirstRunSetupActivity::onEnter() {
  Activity::onEnter();
  startStep(0);
}

void FirstRunSetupActivity::onExit() {
  // Every way out (done, Back, Home gesture, sleep) leaves a settings file. If the write fails, setup
  // opens again on the next boot, since first run is detected by the file being missing.
  if (!SETTINGS.saveToFile()) LOG_ERR("FRS", "Could not save settings; setup will run again on next boot");
  Activity::onExit();
}

void FirstRunSetupActivity::startStep(const int stepIndex) {
  if (stepIndex >= kStepCount) {
    onGoHome();
    return;
  }
  auto step = kSteps[stepIndex](renderer, mappedInput);
  if (!step) {
    LOG_ERR("FRS", "OOM: setup step %d", stepIndex);
    onGoHome();
    return;
  }
  startActivityForResult(std::move(step),
                         [this, stepIndex](const ActivityResult& stepResult) { onStepResult(stepIndex, stepResult); });
}

void FirstRunSetupActivity::onStepResult(const int stepIndex, const ActivityResult& stepResult) {
  if (stepResult.isCancelled) {
    onGoHome();
    return;
  }
  startStep(stepIndex + 1);
}
