#pragma once

#include <string>

class ReaderSession;

// Firmware glue (not host-built): saves a finished ReaderSession as a Reading Session Record on the SD card.
namespace readingrecorder {

// Call once per session end, after ReaderSession::endSession(). Does nothing for a session under a minute.
// A worthy session whose clock isn't sane is skipped and raises reading::clockHint() for Home.
// One SD append; never called on a page turn. False when nothing was saved.
bool save(const ReaderSession& session, const std::string& bookPath, const std::string& title, bool finished);

}  // namespace readingrecorder
