#pragma once

#include <cstdint>

#include "activities/Activity.h"
#include "reading/ReadingLog.h"

// Reading stats (issue #59): today's and this week's reading minutes and pages, and books finished this week.
// Reached from the Today screen through ActivityManager::goToStats(). Reads only the current and previous month's
// reading files, once, when it opens; Back (or a tap) returns.
// TODO: hit-testing is hand-rolled here; docs/contributing/touch-and-ui.md asks for UiAppHost / FreeInk builders.
class StatsActivity final : public Activity {
 public:
  // No timers or background work while idle: long idle light sleep is safe.
  bool allowsLongIdleSleep() const override { return true; }
  explicit StatsActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : Activity("Stats", renderer, mappedInput) {}

  void onEnter() override;
  void loop() override;
  void render(RenderLock&&) override;

 private:
  reading::Totals today;
  reading::Totals week;
  bool clockSet = false;
  bool readFailed = false;
};
