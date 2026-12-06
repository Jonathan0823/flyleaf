#include "ReadingRecorder.h"

#include <Logging.h>
#include <esp_random.h>

#include "ClockHint.h"
#include "ReadingLog.h"
#include "activities/reader/ReaderSession.h"
#include "habits/HabitLinker.h"
#include "records/RecordId.h"
#include "records/SdRecordIo.h"

namespace readingrecorder {

bool save(const ReaderSession& session, const std::string& bookPath, const std::string& title, const bool finished) {
  if (!session.isRecordWorthy()) return false;
  if (!records::clockIsSane(session.recordStart())) {
    reading::clockHint().noteSessionSkipped();
    LOG_INF("READ", "session not saved: the clock is not set");
    return false;
  }

  reading::SessionRecord rec;
  rec.id = records::makeId(session.recordEnd() * 1000, esp_random() & 0x3FFFFFFFu);
  rec.book = bookPath;
  rec.title = title;
  rec.start = session.recordStart();
  rec.end = session.recordEnd();
  rec.seconds = session.recordSeconds();
  rec.pages = session.recordPages();
  rec.startBp = session.recordStartBp();
  rec.endBp = session.recordEndBp();
  rec.finished = session.finishedBook(finished);

  reading::ReadingLog log(records::SdRecordIo::instance());
  const auto result = log.append(rec, rec.end);
  if (result != reading::ReadingLog::Result::Ok) {
    LOG_ERR("READ", "session not saved (result %d)", static_cast<int>(result));
    return false;
  }
  habitlinker::onReadingSaved(rec.start);  // the Linked Habit check: only here, when a session was saved
  return true;
}

}  // namespace readingrecorder
