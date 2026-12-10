#include "StatsActivity.h"

#include <GfxRenderer.h>
#include <I18n.h>
#include <TrustedTime.h>

#include <cstdio>
#include <ctime>

#include "components/FlyleafCards.h"
#include "components/FlyleafStyle.h"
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

  if (!clockSet || readFailed) {
    const char* message = !clockSet ? tr(STR_SET_CLOCK_HINT) : tr(STR_STATS_UNAVAILABLE);
    const std::string fitted = renderer.truncatedText(UI_10_FONT_ID, message, contentWidth, EpdFontFamily::REGULAR);
    renderer.drawText(UI_10_FONT_ID, x, y, fitted.c_str(), true, EpdFontFamily::REGULAR);
  } else {
    const int gap = metrics.verticalSpacing + 4;
    const auto grid = flyleafcards::grid(contentWidth, gap);
    const int cardH = lineHeight + 24;
    const int labelFont = SMALL_FONT_ID;

    // A section: its name in spaced capitals over a 2 px rule, then the cards below.
    const auto section = [&](const char* name) {
      char caps[48];
      flyleafstyle::asciiCapitals(name, caps, sizeof(caps));
      flyleafstyle::sectionLabel(renderer, labelFont, x, y + renderer.getFontAscenderSize(labelFont), caps,
                                 contentWidth);
      y += renderer.getLineHeight(labelFont) + 8;
      flyleafstyle::sectionRule(renderer, x, y, contentWidth);
      y += 8;
    };
    // A card holding one bold line, centred in it; `index` places it in the grid, counted from the section's first.
    const auto card = [&](const int index, const char* text) {
      const int col = index % grid.columns;
      const int cx = flyleafcards::cardX(grid, x, col);
      const int cy = y + (index / grid.columns) * (cardH + gap);
      flyleafstyle::card(renderer, cx, cy, grid.cardW, cardH, false, flyleafstyle::kSmallCardRadius);
      const std::string fitted = renderer.truncatedText(UI_10_FONT_ID, text, grid.cardW - 24, EpdFontFamily::BOLD);
      renderer.drawText(UI_10_FONT_ID, cx + 12, cy + (cardH - lineHeight) / 2, fitted.c_str(), true,
                        EpdFontFamily::BOLD);
    };

    char line[64];
    section(tr(STR_STATS_TODAY));
    snprintf(line, sizeof(line), tr(STR_STATS_MIN_PAGES), static_cast<unsigned>(today.minutes()),
             static_cast<unsigned>(today.pages));
    card(0, line);
    y += flyleafcards::cardsHeight(grid, 1, cardH) + gap * 2;

    section(tr(STR_STATS_THIS_WEEK));
    snprintf(line, sizeof(line), tr(STR_STATS_MIN_PAGES), static_cast<unsigned>(week.minutes()),
             static_cast<unsigned>(week.pages));
    card(0, line);
    snprintf(line, sizeof(line), tr(STR_STATS_BOOKS_FINISHED), static_cast<unsigned>(week.booksFinished));
    card(1, line);
  }

  const auto labels = mappedInput.mapLabels(tr(STR_BACK), "", "", "");
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);

  renderer.displayBuffer();
}
