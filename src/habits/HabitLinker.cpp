#include "HabitLinker.h"

#include <Logging.h>
#include <esp_random.h>

#include "LinkedCheck.h"
#include "day/DayClock.h"
#include "reading/ClockHint.h"
#include "records/SdRecordIo.h"

namespace habitlinker {

namespace {

void report(const Saved& saved) {
  const Outcome outcome =
      check(records::SdRecordIo::instance(), localday::current(), saved, esp_random() & 0x3FFFFFFFu);
  if (outcome.clockMissing)
    reading::clockHint().noteSessionSkipped();  // a Tick that could not be made: Home asks for the clock
  if (outcome.ticked > 0) LOG_INF("HABIT", "%u Linked Habit(s) ticked", static_cast<unsigned>(outcome.ticked));
}

}  // namespace

void onReadingSaved(const int64_t sessionStart) { report(Saved::readingSession(sessionStart)); }

void onFocusCompleted(const int64_t sessionStart) { report(Saved::focusSession(sessionStart)); }

void onExpenseSaved(const int64_t day, const std::optional<int64_t> previousDay) {
  report(Saved::expense(day, previousDay));
}

}  // namespace habitlinker
