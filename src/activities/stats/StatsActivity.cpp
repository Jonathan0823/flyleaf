#include "StatsActivity.h"

#include <GfxRenderer.h>
#include <I18n.h>
#include <TrustedTime.h>

#include <cstdio>
#include <ctime>

#include "components/UITheme.h"
#include "fontIds.h"
#include "records/Record.h"
#include "records/SdRecordIo.h"

int64_t StatsActivity::localDayStart(const int64_t epoch, const int daysBack) {
  const time_t t = static_cast<time_t>(epoch);
  struct tm local{};
  if (localtime_r(&t, &local) == nullptr) return epoch - (epoch % 86400) - static_cast<int64_t>(daysBack) * 86400;
  local.tm_hour = 0;
  local.tm_min = 0;
  local.tm_sec = 0;
  local.tm_mday -= daysBack;
  local.tm_isdst = -1;
  return static_cast<int64_t>(mktime(&local));
}

void StatsActivity::onEnter() {
  Activity::onEnter();
  today = {};
  week = {};
  readFailed = false;

  const int64_t now = trustedtime::trustedNow();
  clockSet = records::clockIsSane(now);
  if (clockSet) {
    const int64_t todayStart = localDayStart(now);
    const int64_t tomorrow = localDayStart(now, -1);
    const time_t t = static_cast<time_t>(now);
    struct tm local{};
    int sinceMonday = 0;
    if (localtime_r(&t, &local) != nullptr) sinceMonday = (local.tm_wday + 6) % 7;  // weeks start on Monday
    const int64_t weekStart = localDayStart(now, sinceMonday);

    reading::ReadingLog log(records::SdRecordIo::instance());
    readFailed = !log.totalsBetween(todayStart, tomorrow, today) || !log.totalsBetween(weekStart, tomorrow, week);
  }
  requestUpdate();
}

void StatsActivity::loop() {
  int x = 0;
  int y = 0;
  if (mappedInput.wasReleased(MappedInputManager::Button::Back) || mappedInput.wasScreenTapped(x, y)) {
    finish();
  }
}

void StatsActivity::render(RenderLock&&) {
  renderer.clearScreen();

  const auto& metrics = UITheme::getInstance().getMetrics();
  const int pageWidth = renderer.getScreenWidth();
  const int x = metrics.contentSidePadding;
  const int contentWidth = pageWidth - 2 * x;
  const int lineHeight = renderer.getLineHeight(UI_10_FONT_ID);

  GUI.drawHeader(renderer, Rect{0, metrics.topPadding, pageWidth, metrics.headerHeight}, tr(STR_STATS_TITLE), nullptr);

  int y = metrics.topPadding + metrics.headerHeight + metrics.verticalSpacing * 2;
  const auto drawLine = [&](const char* text, const EpdFontFamily::Style style) {
    const std::string fitted = renderer.truncatedText(UI_10_FONT_ID, text, contentWidth, style);
    renderer.drawText(UI_10_FONT_ID, x, y, fitted.c_str(), true, style);
    y += lineHeight + metrics.verticalSpacing;
  };

  if (!clockSet) {
    drawLine(tr(STR_SET_CLOCK_HINT), EpdFontFamily::REGULAR);
  } else if (readFailed) {
    drawLine(tr(STR_STATS_UNAVAILABLE), EpdFontFamily::REGULAR);
  } else {
    char line[64];
    drawLine(tr(STR_STATS_TODAY), EpdFontFamily::BOLD);
    snprintf(line, sizeof(line), tr(STR_STATS_MIN_PAGES), static_cast<unsigned>(today.minutes()),
             static_cast<unsigned>(today.pages));
    drawLine(line, EpdFontFamily::REGULAR);
    y += metrics.verticalSpacing;

    drawLine(tr(STR_STATS_THIS_WEEK), EpdFontFamily::BOLD);
    snprintf(line, sizeof(line), tr(STR_STATS_MIN_PAGES), static_cast<unsigned>(week.minutes()),
             static_cast<unsigned>(week.pages));
    drawLine(line, EpdFontFamily::REGULAR);
    snprintf(line, sizeof(line), tr(STR_STATS_BOOKS_FINISHED), static_cast<unsigned>(week.booksFinished));
    drawLine(line, EpdFontFamily::REGULAR);
  }

  const auto labels = mappedInput.mapLabels(tr(STR_BACK), "", "", "");
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);

  renderer.displayBuffer();
}
