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

  // Start of the local Day (device time zone) `daysBack` Days before the one containing `epoch`, as a UTC epoch.
  // Use it to build the [dayStart, dayEnd) bounds for reading::ReadingLog::minutesRead (e.g. Linked Habits).
  static int64_t localDayStart(int64_t epoch, int daysBack = 0);

 private:
  reading::Totals today;
  reading::Totals week;
  bool clockSet = false;
  bool readFailed = false;
};
