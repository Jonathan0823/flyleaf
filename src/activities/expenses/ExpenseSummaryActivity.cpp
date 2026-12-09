#include "ExpenseSummaryActivity.h"

#include <GfxRenderer.h>
#include <I18n.h>
#include <Logging.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>

#include "ExpenseDayChoice.h"
#include "MappedInputManager.h"
#include "calendar/MonthCalendar.h"
#include "components/UITheme.h"
#include "focus/FocusService.h"
#include "fontIds.h"
#include "records/SdRecordIo.h"
#include "util/LocalUtcOffset.h"
#include "util/TaskDueText.h"

namespace {

// Room kept free at the bottom for the Each Day chart (#102).
constexpr int kEachDayRoom = 190;

// The `index`-th item (0-based) of a comma separated translation, copied into `out`.
void listItem(const char* csv, int index, char* out, size_t outSize) {
  out[0] = '\0';
  const char* p = csv;
  for (int i = 0; i < index && p != nullptr; ++i) {
    p = strchr(p, ',');
    if (p != nullptr) ++p;
  }
  if (p == nullptr) return;
  const char* end = strchr(p, ',');
  size_t n = end != nullptr ? static_cast<size_t>(end - p) : strlen(p);
  if (n >= outSize) n = outSize - 1;
  memcpy(out, p, n);
  out[n] = '\0';
}

void drawCentered(const GfxRenderer& renderer, int fontId, int x, int y, int w, int h, const char* text,
                  EpdFontFamily::Style style) {
  const int tw = renderer.getTextWidth(fontId, text, style);
  const int th = renderer.getLineHeight(fontId);
  renderer.drawText(fontId, x + (w - tw) / 2, y + (h - th) / 2, text, true, style);
}

}  // namespace

ExpenseSummaryActivity::ExpenseSummaryActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, const int year,
                                               const int month)
    : Activity("ExpenseSummary", renderer, mappedInput),
      log(records::SdRecordIo::instance()),
      year(year),
      month(month) {}

void ExpenseSummaryActivity::onEnter() {
  Activity::onEnter();
  reload();  // surfaces a failed read itself
  requestUpdate();
}

void ExpenseSummaryActivity::refreshClock() {
  // FocusService::now() is the trusted clock (0 until it is set); localtime_r applies the timezone.
  const int64_t now = FocusService::now();
  const tasks::DayContext fresh = tasks::makeDayContext(now, localUtcOffsetSeconds(now));
  RenderLock lock(*this);
  day = fresh;
}

void ExpenseSummaryActivity::reload() {
  refreshClock();
  expenses::MonthExpenses current;
  expenses::MonthExpenses earlier;
  bool failed = false;
  bool summed = true;
  int64_t earlierTotal = 0;
  if (day.valid) {
    // A month move cut short by a failure or a power cut is finished first, so no Expense counts twice.
    if (log.resumeMove() != expenses::ExpenseLog::Result::Ok) LOG_ERR("EXPE", "Could not finish a month move");
    failed = !log.load(year, month, current);  // outside the render lock: it reads the card
    int priorYear = year;
    int priorMonth = month;
    calendar::shiftMonth(priorYear, priorMonth, -1);
    // Without last month's file there is no percentage, which is also what a month without Expenses shows.
    if (priorYear >= 1970) {
      if (log.load(priorYear, priorMonth, earlier)) {
        earlierTotal = earlier.total();
      } else {
        LOG_ERR("EXPE", "Could not read last month's expenses");
      }
    }
  }
  {
    RenderLock lock(*this);
    loadFailed = failed;
    lastMonthTotal = earlierTotal;
    const int64_t first = tasks::dayOfCivil(year, month, 1);
    const int length = tasks::monthLength(year, month);
    spend.build(current.items, first, length);
    expenseCount = expenses::countIn(current.items, first, length);
    summed = expenses::categoryTotals(current.items, first, length, categories);
  }
  if (failed) {
    LOG_ERR("EXPE", "Could not read the month's expenses");
    showMessage(StrId::STR_EXPENSES_LOAD_FAILED);
  } else if (!summed) {
    LOG_ERR("EXPE", "OOM: category sums");
    showMessage(StrId::STR_EXPENSES_NO_MEMORY);
  }
}

void ExpenseSummaryActivity::moveMonth(const int delta) {
  refreshClock();
  if (!day.valid) return;
  int y = year;
  int m = month;
  if (!expenses::shiftViewedMonth(y, m, delta, day.today)) return;  // nothing after this month
  year = y;
  month = m;
  reload();
  requestUpdate();
}

void ExpenseSummaryActivity::showMessage(StrId message) {
  showExpenseMessage(optionPopup, message);
  requestUpdate();
}

ExpenseSummaryActivity::Layout ExpenseSummaryActivity::layout() const {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const int lh = renderer.getLineHeight(UI_10_FONT_ID);
  const int sh = renderer.getLineHeight(SMALL_FONT_ID);
  Layout l;
  l.gap = metrics.verticalSpacing;
  l.left = metrics.contentSidePadding;
  l.width = renderer.getScreenWidth() - 2 * l.left;
  int y = metrics.topPadding + metrics.headerHeight + l.gap;
  l.navY = y;
  l.navH = std::max(lh + 16, 40);
  l.arrowW = std::max(l.navH, 56);
  y += l.navH + l.gap;
  l.cardsY = y;
  l.cardW = (l.width - l.gap) / 2;
  l.cardH = 2 * sh + lh + 14;
  y += 2 * l.cardH + l.gap * 2;
  l.categoryY = y;
  l.rowH = lh + 8;
  l.barsY = y + lh + 8;
  l.barsBottom = renderer.getScreenHeight() - metrics.buttonHintsHeight - l.gap - kEachDayRoom;
  l.dayTitleY = l.barsBottom + l.gap;
  l.dayTop = l.dayTitleY + lh + 6;
  l.dayBase = renderer.getScreenHeight() - metrics.buttonHintsHeight - l.gap - sh - 4;  // labels hang below it
  return l;
}

void ExpenseSummaryActivity::handleTap(const int x, const int y) {
  const Layout l = layout();
  if (y < l.navY || y >= l.navY + l.navH) return;
  if (x >= l.left && x < l.left + l.arrowW) moveMonth(-1);
  if (x >= l.left + l.width - l.arrowW && x < l.left + l.width) moveMonth(1);
}

void ExpenseSummaryActivity::loop() {
  if (optionPopup.handleInput(mappedInput, [this] { requestUpdate(); })) return;
  if (mappedInput.wasPressed(MappedInputManager::Button::Back)) {
    finish();
    return;
  }
  if (mappedInput.wasPressed(MappedInputManager::Button::Left)) {
    moveMonth(-1);
    return;
  }
  if (mappedInput.wasPressed(MappedInputManager::Button::Right)) {
    moveMonth(1);
    return;
  }
  int x = 0;
  int y = 0;
  if (mappedInput.wasScreenTapped(x, y)) handleTap(x, y);
}

void ExpenseSummaryActivity::drawCards(const Layout& l) const {
  const int lh = renderer.getLineHeight(UI_10_FONT_ID);
  const int sh = renderer.getLineHeight(SMALL_FONT_ID);
  // Four cards: a label, the value, and a line under it.
  const auto card = [&](const int col, const int row, const char* label, const std::string& value,
                        const std::string& sub) {
    const int x = l.left + col * (l.cardW + l.gap);
    const int y = l.cardsY + row * (l.cardH + l.gap);
    const int inner = l.cardW - 16;
    renderer.drawRoundedRect(x, y, l.cardW, l.cardH, 2, 10, true);
    renderer.drawText(SMALL_FONT_ID, x + 8, y + 5, label, true, EpdFontFamily::REGULAR);
    const std::string fittedValue = renderer.truncatedText(UI_10_FONT_ID, value.c_str(), inner, EpdFontFamily::BOLD);
    renderer.drawText(UI_10_FONT_ID, x + 8, y + 5 + sh, fittedValue.c_str(), true, EpdFontFamily::BOLD);
    const std::string fittedSub = renderer.truncatedText(SMALL_FONT_ID, sub.c_str(), inner, EpdFontFamily::REGULAR);
    renderer.drawText(SMALL_FONT_ID, x + 8, y + 7 + sh + lh, fittedSub.c_str(), true, EpdFontFamily::REGULAR);
  };

  const int days = expenses::daysElapsed(year, month, day.today);
  char text[48];

  std::string comparison;
  const int percent = expenses::percentOfLast(spend.total(), lastMonthTotal);
  if (percent >= 0) {
    int priorYear = year;
    int priorMonth = month;
    calendar::shiftMonth(priorYear, priorMonth, -1);
    char priorName[24];
    listItem(tr(STR_HABITS_MONTHS), priorMonth - 1, priorName, sizeof(priorName));
    snprintf(text, sizeof(text), tr(STR_EXPENSES_PERCENT_OF), percent, priorName);
    comparison = text;
  }
  card(0, 0, tr(STR_EXPENSES_TOTAL_SO_FAR), expenses::formatRupiah(spend.total()), comparison);

  snprintf(text, sizeof(text), tr(STR_EXPENSES_OVER_DAYS), days);
  card(1, 0, tr(STR_EXPENSES_PER_DAY), expenses::formatRupiah(expenses::perDay(spend.total(), days)), text);

  const int bigDay = spend.biggestDay();
  card(0, 1, tr(STR_EXPENSES_BIGGEST_DAY), expenses::formatRupiah(spend.biggest()),
       taskDueText(tasks::dayOfCivil(year, month, bigDay), day));

  snprintf(text, sizeof(text), "%d", expenseCount);
  card(1, 1, tr(STR_HOME_EXPENSES), text, tr(STR_EXPENSES_THIS_MONTH));
}

void ExpenseSummaryActivity::drawCategories(const Layout& l) const {
  const int lh = renderer.getLineHeight(UI_10_FONT_ID);
  const int sh = renderer.getLineHeight(SMALL_FONT_ID);
  // By Category: a name, a bar relative to the biggest Category, the short amount and the share.
  renderer.drawText(UI_10_FONT_ID, l.left, l.categoryY, tr(STR_EXPENSES_BY_CATEGORY), true, EpdFontFamily::BOLD);
  const int nameW = l.width * 22 / 100;
  const int valueW = renderer.getTextWidth(SMALL_FONT_ID, "999.9jt  100%", EpdFontFamily::REGULAR);
  const int barX = l.left + nameW;
  const int barW = std::max(l.width - nameW - valueW - 8, 20);
  const int barH = std::max(lh - 4, 6);
  const int fit = std::max(0, (l.barsBottom - l.barsY) / l.rowH);
  const int shown = std::min(static_cast<int>(categories.size()), fit);
  const int64_t top = categories.empty() ? 1 : categories.front().amount;
  for (int i = 0; i < shown; ++i) {
    const expenses::CategoryTotal& c = categories[static_cast<size_t>(i)];
    const int rowY = l.barsY + i * l.rowH;
    const std::string name = renderer.truncatedText(UI_10_FONT_ID, c.name, nameW - 8, EpdFontFamily::REGULAR);
    renderer.drawText(UI_10_FONT_ID, l.left, rowY, name.c_str(), true, EpdFontFamily::REGULAR);
    const int barY = rowY + (lh - barH) / 2;
    const int filled = std::max(4, static_cast<int>(static_cast<int64_t>(barW) * c.amount / std::max<int64_t>(top, 1)));
    renderer.fillRect(barX, barY, filled, barH, true);
    renderer.drawRect(barX, barY, barW, barH, true);
    char value[32];
    snprintf(value, sizeof(value), "%s  %d%%", expenses::shortAmount(c.amount).c_str(),
             expenses::sharePercent(c.amount, spend.total()));
    const int vw = renderer.getTextWidth(SMALL_FONT_ID, value, EpdFontFamily::REGULAR);
    renderer.drawText(SMALL_FONT_ID, l.left + l.width - vw, rowY + (lh - sh) / 2, value, true, EpdFontFamily::REGULAR);
  }
}

void ExpenseSummaryActivity::drawEachDay(const Layout& l) const {
  const int sh = renderer.getLineHeight(SMALL_FONT_ID);
  const int right = l.left + l.width;
  renderer.drawText(UI_10_FONT_ID, l.left, l.dayTitleY, tr(STR_EXPENSES_EACH_DAY), true, EpdFontFamily::BOLD);

  const int days = tasks::monthLength(year, month);
  const int elapsed = expenses::daysElapsed(year, month, day.today);
  const int height = l.dayBase - l.dayTop;
  const int64_t biggest = spend.biggest();
  for (int dom = 1; dom <= days; ++dom) {
    const int start = l.left + expenses::dayColumnStart(dom - 1, days, l.width);
    const int end = l.left + expenses::dayColumnStart(dom, days, l.width);
    if (dom > elapsed) {  // a future Day: only a dotted baseline tick
      for (int x = start + 1; x < end - 1; x += 2) renderer.drawPixel(x, l.dayBase, true);
      continue;
    }
    const int h = expenses::dayBarHeight(spend.on(dom), biggest, height);
    if (h > 0) renderer.fillRect(start + 1, l.dayBase - h, std::max(1, end - start - 2), h, true);
  }

  // The dashed average over the Days elapsed, labelled with its short amount (the Per day card's number).
  const int64_t average = expenses::perDay(spend.total(), elapsed);
  if (average > 0) {
    const int avgY = l.dayBase - expenses::dayBarHeight(average, biggest, height);
    for (int x = l.left; x < right; x += 8) renderer.drawLine(x, avgY, std::min(x + 4, right), avgY, true);
    char text[32];
    snprintf(text, sizeof(text), tr(STR_EXPENSES_AVG), expenses::shortAmount(average).c_str());
    const int tw = renderer.getTextWidth(SMALL_FONT_ID, text, EpdFontFamily::REGULAR);
    renderer.drawText(SMALL_FONT_ID, right - tw, avgY - sh, text, true, EpdFontFamily::REGULAR);
  }

  renderer.drawLine(l.left, l.dayBase, right, l.dayBase, 2, true);
  for (const int dom : {1, 8, 15, 22, 29}) {
    if (dom > days) continue;
    char label[4];
    snprintf(label, sizeof(label), "%d", dom);
    const int start = l.left + expenses::dayColumnStart(dom - 1, days, l.width);
    const int end = l.left + expenses::dayColumnStart(dom, days, l.width);
    const int tw = renderer.getTextWidth(SMALL_FONT_ID, label, EpdFontFamily::REGULAR);
    renderer.drawText(SMALL_FONT_ID, (start + end) / 2 - tw / 2, l.dayBase + 4, label, true, EpdFontFamily::REGULAR);
  }
}

void ExpenseSummaryActivity::render(RenderLock&&) {
  if (optionPopup.processRender(renderer, mappedInput)) return;
  renderer.clearScreen();
  const auto& metrics = UITheme::getInstance().getMetrics();
  const int pageWidth = renderer.getScreenWidth();
  GUI.drawHeader(renderer, Rect{0, metrics.topPadding, pageWidth, metrics.headerHeight}, tr(STR_EXPENSES_SUMMARY_TITLE),
                 nullptr);
  const Layout l = layout();
  const auto labels = mappedInput.mapLabels(tr(STR_BACK), "", tr(STR_EXPENSES_MONTH_PREV), tr(STR_EXPENSES_MONTH_NEXT));

  if (!day.valid) {
    const std::string fitted =
        renderer.truncatedText(UI_10_FONT_ID, tr(STR_TASKS_SET_CLOCK_FIRST), l.width, EpdFontFamily::REGULAR);
    renderer.drawText(UI_10_FONT_ID, l.left, l.navY, fitted.c_str(), true, EpdFontFamily::REGULAR);
    GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
    renderer.displayBuffer();
    return;
  }

  int nowYear = 0, nowMonth = 0, nowDom = 0;
  tasks::civilOfDay(day.today, nowYear, nowMonth, nowDom);
  const bool viewingNow = year == nowYear && month == nowMonth;
  char monthName[24];
  listItem(tr(STR_HABITS_MONTHS), month - 1, monthName, sizeof(monthName));

  // Month row: "<"  December 2026  ">" (no later month than this one)
  {
    char title[48];
    snprintf(title, sizeof(title), "%s %d", monthName, year);
    renderer.drawRoundedRect(l.left, l.navY, l.arrowW, l.navH, 2, 8, true);
    drawCentered(renderer, UI_10_FONT_ID, l.left, l.navY, l.arrowW, l.navH, "<", EpdFontFamily::BOLD);
    if (!viewingNow) {
      renderer.drawRoundedRect(l.left + l.width - l.arrowW, l.navY, l.arrowW, l.navH, 2, 8, true);
      drawCentered(renderer, UI_10_FONT_ID, l.left + l.width - l.arrowW, l.navY, l.arrowW, l.navH, ">",
                   EpdFontFamily::BOLD);
    }
    drawCentered(renderer, UI_10_FONT_ID, l.left + l.arrowW, l.navY, l.width - 2 * l.arrowW, l.navH, title,
                 EpdFontFamily::BOLD);
  }

  if (expenseCount == 0) {
    if (!loadFailed) {
      renderer.drawText(UI_10_FONT_ID, l.left, l.cardsY + 4, tr(STR_EXPENSES_NONE_THIS_MONTH), true,
                        EpdFontFamily::REGULAR);
    } else {
      const std::string fitted =
          renderer.truncatedText(UI_10_FONT_ID, tr(STR_EXPENSES_LOAD_FAILED), l.width, EpdFontFamily::REGULAR);
      renderer.drawText(UI_10_FONT_ID, l.left, l.cardsY + 4, fitted.c_str(), true, EpdFontFamily::REGULAR);
    }
    GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
    renderer.displayBuffer();
    return;
  }

  drawCards(l);
  drawCategories(l);
  drawEachDay(l);

  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
  renderer.displayBuffer();  // default (fast) refresh
}
