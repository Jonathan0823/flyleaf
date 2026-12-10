#include "ExpenseSummaryActivity.h"

#include <FreeInkUI.h>
#include <GfxRenderer.h>
#include <I18n.h>
#include <Logging.h>

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <string>

#include "ExpenseDayChoice.h"
#include "MappedInputManager.h"
#include "calendar/MonthCalendar.h"
#include "components/FlyleafStyle.h"
#include "components/MonthNavRow.h"
#include "components/UITheme.h"
#include "focus/FocusService.h"
#include "fontIds.h"
#include "records/SdRecordIo.h"
#include "util/LocalUtcOffset.h"
#include "util/TaskDueText.h"

namespace fui = freeink::ui;

namespace {

// Room kept free at the bottom for the Each Day chart (#102) when the sections are stacked.
constexpr int kEachDayRoom = 190;
// Fewer Category rows than this beside the cards and the chart means the sections go side by side instead.
constexpr int kMinStackedRows = 3;

tasks::DayContext readClock() {
  // FocusService::now() is the trusted clock (0 until it is set); localtime_r applies the timezone.
  const int64_t now = FocusService::now();
  return tasks::makeDayContext(now, localUtcOffsetSeconds(now));
}

// Copies `text` into `out`, cut with "..." to fit `maxWidth`. Unlike GfxRenderer::truncatedText it builds no
// std::string, so a repaint allocates nothing. `cap` is at least 8.
void fitText(const GfxRenderer& renderer, const int fontId, const char* text, const int maxWidth,
             const EpdFontFamily::Style style, char* out, const size_t cap) {
  const size_t full = strlen(text);
  size_t len = std::min(full, cap - 4);
  memcpy(out, text, len);
  out[len] = '\0';
  if (len == full && renderer.getTextWidth(fontId, out, style) <= maxWidth) return;
  while (len > 0) {
    --len;
    while (len > 0 && (static_cast<unsigned char>(out[len]) & 0xC0) == 0x80) --len;  // not inside a UTF-8 sequence
    memcpy(out + len, "...", 4);
    if (renderer.getTextWidth(fontId, out, style) <= maxWidth) return;
  }
  memcpy(out, "...", 4);
}

}  // namespace

ExpenseSummaryActivity::ExpenseSummaryActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, const int year,
                                               const int month)
    : Activity("ExpenseSummary", renderer, mappedInput),
      UiAppHost(renderer),
      log(records::SdRecordIo::instance()),
      year(year),
      month(month) {}

void ExpenseSummaryActivity::onEnter() {
  Activity::onEnter();
  resetUi();
  app.on(ACTION_SUMMARY, &ExpenseSummaryActivity::onAction, this);
  app.setScreen(&ExpenseSummaryActivity::screenTrampoline, this);
  reload(year, month);  // surfaces a failed read itself
  requestUpdate();
}

void ExpenseSummaryActivity::reload(const int targetYear, const int targetMonth) {
  const tasks::DayContext fresh = readClock();
  expenses::MonthExpenses current;
  expenses::MonthExpenses earlier;
  bool failed = false;
  bool summed = true;
  int64_t earlierTotal = 0;
  if (fresh.valid) {
    // A month move cut short by a failure or a power cut is finished first, so no Expense counts twice.
    if (log.resumeMove() != expenses::ExpenseLog::Result::Ok) LOG_ERR("EXPE", "Could not finish a month move");
    failed = !log.load(targetYear, targetMonth, current);  // outside the render lock: it reads the card
    int priorYear = targetYear;
    int priorMonth = targetMonth;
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
    // The month, the clock and every sum change together: a render in between never labels old sums with a new month.
    RenderLock lock(*this);
    year = targetYear;
    month = targetMonth;
    day = fresh;
    loadFailed = failed;
    lastMonthTotal = earlierTotal;
    firstCategory = 0;
    const int64_t first = tasks::dayOfCivil(year, month, 1);
    const int length = tasks::monthLength(year, month);
    spend.build(current.items, first, length);
    expenseCount = expenses::countIn(current.items, first, length);
    summed = expenses::categoryTotals(current.items, first, length, categories);
    for (expenses::CategoryTotal& c : categories) {
      snprintf(c.label, sizeof(c.label), "%s  %d%%", expenses::shortAmount(c.amount).c_str(),
               expenses::sharePercent(c.amount, spend.total()));
    }

    // The card texts, formatted here so a repaint only draws them.
    std::fill(std::begin(cardText), std::end(cardText), CardText{});
    if (fresh.valid) {
      const int days = expenses::daysElapsed(year, month, day.today);
      const int64_t wide = expenses::percentOfLast(spend.total(), lastMonthTotal);
      snprintf(cardText[0].value, sizeof(cardText[0].value), "%s", expenses::formatRupiah(spend.total()).c_str());
      if (wide >= 0) {
        int priorYear = year;
        int priorMonth = month;
        calendar::shiftMonth(priorYear, priorMonth, -1);
        char priorName[24];
        monthnav::listItem(tr(STR_HABITS_MONTHS), priorMonth - 1, priorName, sizeof(priorName));
        snprintf(cardText[0].sub, sizeof(cardText[0].sub), tr(STR_EXPENSES_PERCENT_OF), static_cast<long long>(wide),
                 priorName);
      }
      snprintf(cardText[1].value, sizeof(cardText[1].value), "%s",
               expenses::formatRupiah(expenses::perDay(spend.total(), days)).c_str());
      snprintf(cardText[1].sub, sizeof(cardText[1].sub), tr(STR_EXPENSES_OVER_DAYS), days);
      snprintf(cardText[2].value, sizeof(cardText[2].value), "%s", expenses::formatRupiah(spend.biggest()).c_str());
      snprintf(cardText[2].sub, sizeof(cardText[2].sub), "%s",
               taskDueText(tasks::dayOfCivil(year, month, spend.biggestDay()), day).c_str());
      snprintf(cardText[3].value, sizeof(cardText[3].value), "%d", expenseCount);
      snprintf(cardText[3].sub, sizeof(cardText[3].sub), "%s", tr(STR_EXPENSES_THIS_MONTH));
    }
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
  const tasks::DayContext now = readClock();
  if (!now.valid) return;
  int y = year;
  int m = month;
  if (!expenses::shiftViewedMonth(y, m, delta, now.today)) return;  // nothing after this month
  reload(y, m);                                                     // publishes the new month with its sums
  requestUpdate();
}

int ExpenseSummaryActivity::categoryRows(const Layout& l) const {
  const int fit = (l.barsBottom - l.barsY) / l.rowH;
  return fit <= 0 ? 0 : expenses::categoryPageRows(static_cast<int>(categories.size()), fit);
}

void ExpenseSummaryActivity::movePage(const int delta) {
  {
    // On non-touch boards drawButtonHints briefly changes the orientation, so layout() is read under the lock.
    RenderLock lock(*this);
    const int next =
        expenses::categoryPageStart(firstCategory, static_cast<int>(categories.size()), categoryRows(layout()), delta);
    if (next == firstCategory) return;
    firstCategory = next;
  }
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
  l.cardH = 2 * sh + lh + 14;
  l.rowH = lh + 8;
  const int bottom = renderer.getScreenHeight() - metrics.buttonHintsHeight - l.gap;
  const int belowCards = l.cardsY + 2 * l.cardH + l.gap * 2;

  // Stacked: cards, then the Categories, then the chart. Kept only while it leaves room for a few Category rows.
  l.cardW = (l.width - l.gap) / 2;
  l.catX = l.chartX = l.left;
  l.catW = l.chartW = l.width;
  l.categoryY = belowCards;
  l.barsY = l.categoryY + lh + 8;
  l.barsBottom = bottom - kEachDayRoom;
  l.dayTitleY = l.barsBottom + l.gap;
  if ((l.barsBottom - l.barsY) / l.rowH < kMinStackedRows) {
    // Side by side (Desk is only 480 high): the cards over the chart on the left, the Categories on the right.
    l.sideBySide = true;
    const int columnGap = l.gap * 3;
    const int leftW = (l.width - columnGap) / 2;
    l.cardW = (leftW - l.gap) / 2;
    l.chartW = leftW;
    l.catX = l.left + leftW + columnGap;
    l.catW = l.width - leftW - columnGap;
    l.categoryY = l.cardsY;
    l.barsY = l.categoryY + lh + 8;
    l.barsBottom = bottom;
    l.dayTitleY = belowCards;
  }
  l.dayTop = l.dayTitleY + lh + 6;
  l.dayBase = bottom - sh - 4;  // labels hang below it
  return l;
}

void ExpenseSummaryActivity::screenTrampoline(UiScreen& screen, void* user) {
  static_cast<const ExpenseSummaryActivity*>(user)->publishControls(screen);
}

void ExpenseSummaryActivity::onAction(const fui::ActionEvent& event, void* user) {
  auto* self = static_cast<ExpenseSummaryActivity*>(user);
  self->app.clearTapFlash();
  switch (event.value) {
    case MonthPrev:
      self->moveMonth(-1);
      break;
    case MonthNext:
      self->moveMonth(1);
      break;
    case CategoryPage:
      self->movePage(1);  // the Categories (and the "+N more" line under them) show the next page
      break;
    default:
      break;
  }
}

// Publishes the hit controls of what render() drew; none overlap.
void ExpenseSummaryActivity::publishControls(UiScreen& screen) const {
  if (!day.valid) return;
  const Layout l = layout();
  auto& frame = screen.frame();
  const auto publish = [&frame](const int x, const int y, const int w, const int h, const Control control) {
    if (w <= 0 || h <= 0) return;
    frame.hit(fui::makeRect(x, y, w, h), ACTION_SUMMARY, static_cast<int16_t>(control), fui::InputTouch);
  };
  int nowYear = 0, nowMonth = 0, nowDom = 0;
  tasks::civilOfDay(day.today, nowYear, nowMonth, nowDom);
  publish(l.left, l.navY, l.arrowW, l.navH, MonthPrev);
  if (year != nowYear || month != nowMonth) publish(l.left + l.width - l.arrowW, l.navY, l.arrowW, l.navH, MonthNext);
  if (expenseCount > 0) publish(l.catX, l.categoryY, l.catW, l.barsBottom + l.rowH - l.categoryY, CategoryPage);
}

void ExpenseSummaryActivity::loop() {
  if (optionPopup.handleInput(mappedInput, [this] { requestUpdate(); })) return;
  const auto touch = routeTouch(mappedInput);
  if (touch.routed) {
    if (app.invalidated()) requestUpdate();
    if (touch) return;
  }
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
  if (mappedInput.wasPressed(MappedInputManager::Button::NavPrevious)) {
    movePage(-1);
    return;
  }
  if (mappedInput.wasPressed(MappedInputManager::Button::NavNext)) {
    movePage(1);
    return;
  }
}

void ExpenseSummaryActivity::drawCards(const Layout& l) const {
  const int lh = renderer.getLineHeight(UI_10_FONT_ID);
  const int sh = renderer.getLineHeight(SMALL_FONT_ID);
  // Four cards: a label, the value, and a line under it (the texts were formatted when the month loaded).
  const auto card = [&](const int col, const int row, const char* label, const CardText& text) {
    const int x = l.left + col * (l.cardW + l.gap);
    const int y = l.cardsY + row * (l.cardH + l.gap);
    const int inner = l.cardW - 16;
    char fitted[64];
    flyleafstyle::card(renderer, x, y, l.cardW, l.cardH, false, flyleafstyle::kSmallCardRadius);
    renderer.drawText(SMALL_FONT_ID, x + 8, y + 5, label, true, EpdFontFamily::REGULAR);
    fitText(renderer, UI_10_FONT_ID, text.value, inner, EpdFontFamily::BOLD, fitted, sizeof(fitted));
    renderer.drawText(UI_10_FONT_ID, x + 8, y + 5 + sh, fitted, true, EpdFontFamily::BOLD);
    fitText(renderer, SMALL_FONT_ID, text.sub, inner, EpdFontFamily::REGULAR, fitted, sizeof(fitted));
    renderer.drawText(SMALL_FONT_ID, x + 8, y + 7 + sh + lh, fitted, true, EpdFontFamily::REGULAR);
  };
  card(0, 0, tr(STR_EXPENSES_TOTAL_SO_FAR), cardText[0]);
  card(1, 0, tr(STR_EXPENSES_PER_DAY), cardText[1]);
  card(0, 1, tr(STR_EXPENSES_BIGGEST_DAY), cardText[2]);
  card(1, 1, tr(STR_HOME_EXPENSES), cardText[3]);
}

void ExpenseSummaryActivity::drawCategories(const Layout& l) const {
  const int lh = renderer.getLineHeight(UI_10_FONT_ID);
  const int sh = renderer.getLineHeight(SMALL_FONT_ID);
  // By Category: a name, a bar relative to the biggest Category, the short amount and the share.
  renderer.drawText(UI_10_FONT_ID, l.catX, l.categoryY, tr(STR_EXPENSES_BY_CATEGORY), true, EpdFontFamily::BOLD);
  const int nameW = l.catW * 22 / 100;
  const int valueW = renderer.getTextWidth(SMALL_FONT_ID, "999.9jt  100%", EpdFontFamily::REGULAR);
  const int barX = l.catX + nameW;
  const int barW = std::max(l.catW - nameW - valueW - 8, 20);
  const int barH = std::max(lh - 4, 6);
  const int count = static_cast<int>(categories.size());
  const int rows = categoryRows(l);
  const int first = count == 0 ? 0 : std::clamp(firstCategory, 0, count - 1);
  const int shown = std::min(rows, count - first);
  const int64_t top = categories.empty() ? 1 : categories.front().amount;
  for (int i = 0; i < shown; ++i) {
    const expenses::CategoryTotal& c = categories[static_cast<size_t>(first + i)];
    const int rowY = l.barsY + i * l.rowH;
    char name[64];
    fitText(renderer, UI_10_FONT_ID, c.name, nameW - 8, EpdFontFamily::REGULAR, name, sizeof(name));
    renderer.drawText(UI_10_FONT_ID, l.catX, rowY, name, true, EpdFontFamily::REGULAR);
    const int barY = rowY + (lh - barH) / 2;
    const int filled = std::max(4, static_cast<int>(static_cast<int64_t>(barW) * c.amount / std::max<int64_t>(top, 1)));
    renderer.fillRect(barX, barY, filled, barH, true);
    renderer.drawRect(barX, barY, barW, barH, true);
    const int vw = renderer.getTextWidth(SMALL_FONT_ID, c.label, EpdFontFamily::REGULAR);
    renderer.drawText(SMALL_FONT_ID, l.catX + l.catW - vw, rowY + (lh - sh) / 2, c.label, true, EpdFontFamily::REGULAR);
  }
  if (count > rows && rows > 0) {
    char more[32];
    snprintf(more, sizeof(more), tr(STR_EXPENSES_N_MORE), static_cast<unsigned>(count - shown));
    renderer.drawText(UI_10_FONT_ID, l.catX, l.barsY + shown * l.rowH, more, true, EpdFontFamily::BOLD);
  }
}

void ExpenseSummaryActivity::drawEachDay(const Layout& l) const {
  const int sh = renderer.getLineHeight(SMALL_FONT_ID);
  const int right = l.chartX + l.chartW;
  renderer.drawText(UI_10_FONT_ID, l.chartX, l.dayTitleY, tr(STR_EXPENSES_EACH_DAY), true, EpdFontFamily::BOLD);

  const int days = tasks::monthLength(year, month);
  const int elapsed = expenses::daysElapsed(year, month, day.today);
  const int height = l.dayBase - l.dayTop;
  const int64_t biggest = spend.biggest();
  for (int dom = 1; dom <= days; ++dom) {
    const int start = l.chartX + expenses::dayColumnStart(dom - 1, days, l.chartW);
    const int end = l.chartX + expenses::dayColumnStart(dom, days, l.chartW);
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
    for (int x = l.chartX; x < right; x += 8) renderer.drawLine(x, avgY, std::min(x + 4, right), avgY, true);
    char text[32];
    snprintf(text, sizeof(text), tr(STR_EXPENSES_AVG), expenses::shortAmount(average).c_str());
    const int tw = renderer.getTextWidth(SMALL_FONT_ID, text, EpdFontFamily::REGULAR);
    renderer.drawText(SMALL_FONT_ID, right - tw, avgY - sh, text, true, EpdFontFamily::REGULAR);
  }

  renderer.drawLine(l.chartX, l.dayBase, right, l.dayBase, 2, true);
  for (const int dom : {1, 8, 15, 22, 29}) {
    if (dom > days) continue;
    char label[4];
    snprintf(label, sizeof(label), "%d", dom);
    const int start = l.chartX + expenses::dayColumnStart(dom - 1, days, l.chartW);
    const int end = l.chartX + expenses::dayColumnStart(dom, days, l.chartW);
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
    char fitted[96];
    fitText(renderer, UI_10_FONT_ID, tr(STR_TASKS_SET_CLOCK_FIRST), l.width, EpdFontFamily::REGULAR, fitted,
            sizeof(fitted));
    renderer.drawText(UI_10_FONT_ID, l.left, l.navY, fitted, true, EpdFontFamily::REGULAR);
    renderUi();
    GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
    renderer.displayBuffer();
    return;
  }

  int nowYear = 0, nowMonth = 0, nowDom = 0;
  tasks::civilOfDay(day.today, nowYear, nowMonth, nowDom);
  const bool viewingNow = year == nowYear && month == nowMonth;
  // Month row: "<"  December 2026  ">" (no later month than this one)
  monthnav::draw(renderer, {l.left, l.width, l.navY, l.navH, l.arrowW}, year, month, !viewingNow, /*rounded=*/true);

  if (expenseCount == 0) {
    if (!loadFailed) {
      renderer.drawText(UI_10_FONT_ID, l.left, l.cardsY + 4, tr(STR_EXPENSES_NONE_THIS_MONTH), true,
                        EpdFontFamily::REGULAR);
    } else {
      char fitted[96];
      fitText(renderer, UI_10_FONT_ID, tr(STR_EXPENSES_LOAD_FAILED), l.width, EpdFontFamily::REGULAR, fitted,
              sizeof(fitted));
      renderer.drawText(UI_10_FONT_ID, l.left, l.cardsY + 4, fitted, true, EpdFontFamily::REGULAR);
    }
    renderUi();
    GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
    renderer.displayBuffer();
    return;
  }

  drawCards(l);
  drawCategories(l);
  drawEachDay(l);

  renderUi();
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
  renderer.displayBuffer();  // default (fast) refresh
}
