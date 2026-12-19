#include "ExpensesActivity.h"

#include <GfxRenderer.h>
#include <I18n.h>
#include <Logging.h>
#include <Memory.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>

#include "CrossPointSettings.h"
#include "ExpenseDayChoice.h"
#include "ExpenseEntryActivity.h"
#include "ExpenseSummaryActivity.h"
#include "MappedInputManager.h"
#include "NotePickerActivity.h"
#include "RecentExpenses.h"
#include "SelectedCurrency.h"
#include "activities/ActivityManager.h"
#include "activities/util/KeyboardEntryActivity.h"
#include "components/FlyleafStyle.h"
#include "components/MonthNavRow.h"
#include "components/UITheme.h"
#include "day/Day.h"
#include "expenses/CategoryLabels.h"
#include "expenses/ExpensePaging.h"
#include "focus/FocusService.h"
#include "fontIds.h"
#include "habits/HabitLinker.h"
#include "records/SdRecordIo.h"
#include "util/TaskDueText.h"

namespace fui = freeink::ui;

namespace {

using monthnav::drawCentered;
using monthnav::listItem;

// A shading level (expenses::shadeLevel) as a fill: 1 light dither, 2 darker dither, 3 solid black.
void fillShade(const GfxRenderer& renderer, int x, int y, int w, int h, int level) {
  if (level == 1) renderer.fillRectDither(x, y, w, h, Color::LightGray);
  if (level == 2) renderer.fillRectDither(x, y, w, h, Color::DarkGray);
  if (level == 3) renderer.fillRect(x, y, w, h, true);
}

}  // namespace

ExpensesActivity::ExpensesActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
    : Activity("Expenses", renderer, mappedInput), UiAppHost(renderer), log(records::SdRecordIo::instance()) {}

void ExpensesActivity::onEnter() {
  Activity::onEnter();
  resetUi();
  weekCollapsed = false;  // a visit always starts on the full calendar
  cal.setWeekStart(calendar::firstWeekday(SETTINGS.weekStart));
  app.setScreen(&ExpensesActivity::screenTrampoline, this);
  reload();  // surfaces a failed read itself
  requestUpdate();
}

void ExpensesActivity::screenTrampoline(UiScreen& screen, void* user) {
  static_cast<ExpensesActivity*>(user)->buildScreen(screen);
}

void ExpensesActivity::refreshClock() {
  // FocusService::now() is the trusted clock (0 until it is set); localtime_r applies the timezone.
  const int64_t now = FocusService::now();
  const tasks::DayContext fresh = localday::contextAt(now);
  RenderLock lock(*this);
  day = fresh;
}

bool ExpensesActivity::dayRolledOver() {
  const tasks::DayContext drawn = day;
  refreshClock();
  if (!localday::changed(drawn, day)) return false;
  // A new Day (or the clock was just set): start again on Today, shown together with its data.
  if (day.valid) {
    int year = 0, monthNumber = 0, dom = 0;
    tasks::civilOfDay(day.today, year, monthNumber, dom);
    reload(year, monthNumber, day.today);
  } else {
    {
      RenderLock lock(*this);
      viewYear = 0;
    }
    reload();
  }
  requestUpdate();
  return true;
}

void ExpensesActivity::reload(const int targetYear, const int targetMonth, const int64_t targetDay) {
  refreshClock();
  expenses::MonthExpenses fresh;
  bool failed = false;
  // The month, Day and row state change only together with the data they describe (below, under the lock): a
  // repaint between the card read and the swap must not pair the new title with the old month.
  int y = viewYear;
  int m = viewMonth;
  int64_t selected = selectedDay;
  bool restart = false;  // first load, or a move to another month: the Day list starts at its top
  if (targetYear != 0) {
    y = targetYear;
    m = targetMonth;
    selected = targetDay;
    restart = true;
  }
  if (day.valid) {
    if (y == 0) {
      int year = 0, monthNumber = 0, dom = 0;
      tasks::civilOfDay(day.today, year, monthNumber, dom);
      y = year;
      m = monthNumber;
      selected = day.today;
      restart = true;
    }
    // The selected Day must be in the month shown.
    const int64_t first = tasks::dayOfCivil(y, m, 1);
    if (selected < first || selected >= first + tasks::monthLength(y, m)) {
      selected = expenses::dayForMonth(y, m, day.today);
    }
    // A month move cut short by a failure or a power cut is finished first, so no Expense counts twice.
    if (log.resumeMove() != expenses::ExpenseLog::Result::Ok) LOG_ERR("EXPE", "Could not finish a month move");
    failed = !log.load(y, m, fresh);  // outside the render lock: it reads the card
  }
  {
    RenderLock lock(*this);
    closeRouting();  // the Day rows the table indexes are about to change
    loadFailed = failed;
    month = std::move(fresh);
    if (y != 0) {
      viewYear = y;
      viewMonth = m;
      selectedDay = selected;
      if (restart) {
        rowSel = -1;
        firstRow = 0;
      }
      cal.setMonth(viewYear, viewMonth);
      int cy = 0, cm = 0, dom = 0;
      tasks::civilOfDay(selectedDay, cy, cm, dom);
      cal.select(dom);
      spend.build(month.items, cal.firstDay(), cal.length(), selectedCurrency());
    }
    const int count = dayCount();
    if (rowSel >= count) rowSel = count - 1;
    if (firstRow >= count) firstRow = 0;
    revealedRow = -1;  // rows may have changed under the button
    refreshTexts();
  }
  if (failed) {
    // Every reload says so: a failed read must not pass for an empty month. A missing file is not a failure.
    LOG_ERR("EXPE", "Could not read the month's expenses");
    showMessage(StrId::STR_EXPENSES_LOAD_FAILED);
  }
}

void ExpensesActivity::refreshTexts() {
  text = ViewText{};
  fitted.valid = false;
  if (!day.valid || viewYear == 0) return;
  int nowYear = 0, nowMonth = 0, nowDom = 0;
  tasks::civilOfDay(day.today, nowYear, nowMonth, nowDom);
  const std::string_view currency = selectedCurrency();
  const int decimals = expenses::currencyDecimals(currency);
  expenses::formatAmount(text.monthTotal, month.total(currency), currency);
  if (viewYear == nowYear && viewMonth == nowMonth) {
    expenses::formatAmount(text.todayTotal, spend.on(nowDom), currency);
  }
  // "Month" plus a note when the month holds Expenses in other currencies (they are never added in).
  const int others = month.countOther(currency);
  if (others > 0) {
    char note[40];
    formatOtherCurrencies(note, sizeof(note), others);
    snprintf(text.monthLabel, sizeof(text.monthLabel), "%s  %s", tr(STR_EXPENSES_MONTH), note);
  } else {
    snprintf(text.monthLabel, sizeof(text.monthLabel), "%s", tr(STR_EXPENSES_MONTH));
  }
  for (int dom = 1; dom <= cal.length() && dom < 32; ++dom) {
    const int64_t amount = spend.on(dom);
    if (amount > 0)
      snprintf(text.cell[dom], sizeof(text.cell[dom]), "%s", expenses::shortAmount(amount, decimals).c_str());
  }
  // A Day whose Expenses are all in other currencies has no total in this one: show none rather than a zero.
  const int64_t dayTotal = month.totalOn(selectedDay, currency);
  if (dayTotal > 0 || dayCount() == 0) expenses::formatAmount(text.dayTotal, dayTotal, currency);
  const std::string due = taskDueText(selectedDay, day);
  if (selectedDay == day.today) {
    snprintf(text.heading, sizeof(text.heading), "%s  (%s)", due.c_str(), tr(STR_TASKS_TODAY));
  } else {
    snprintf(text.heading, sizeof(text.heading), "%s", due.c_str());
  }
}

int ExpensesActivity::dayCount() const {
  return static_cast<int>(std::count_if(month.items.begin(), month.items.end(),
                                        [this](const expenses::Expense& e) { return e.day == selectedDay; }));
}

const expenses::Expense* ExpensesActivity::nthOfDay(const int n) const {
  int seen = 0;
  for (const expenses::Expense& e : month.items) {
    if (e.day != selectedDay) continue;
    if (seen == n) return &e;
    ++seen;
  }
  return nullptr;
}

ExpensesActivity::Layout ExpensesActivity::layout() {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const int pageWidth = renderer.getScreenWidth();
  const int pageHeight = renderer.getScreenHeight();
  const int lh = renderer.getLineHeight(UI_10_FONT_ID);
  const int sh = renderer.getLineHeight(SMALL_FONT_ID);
  const int gap = metrics.verticalSpacing;
  Layout l;
  l.left = metrics.contentSidePadding;
  l.width = pageWidth - 2 * l.left;
  l.navY = metrics.topPadding + metrics.headerHeight + gap;
  l.navH = std::max(lh + 16, 40);
  l.arrowW = std::max(l.navH, 56);
  l.totalsH = sh + lh + 8;
  l.weekdayH = sh + 6;
  l.rowH = lh + sh + 8;
  l.legendH = sh + 10;
  l.headingH = lh + 8;
  l.toggleW = std::max(l.navH, 44);
  l.listBottom = pageHeight - metrics.buttonHintsHeight - gap;
  // A cell stacks its number (an ascender-high band) over its amount line when 6 px of padding still leave both
  // (drawGrid's `cramped`).
  const int minCell = renderer.getFontAscenderSize(UI_10_FONT_ID) + 4 + sh + 8;
  l.pagingH = lh + 6;

  // Stacked: month row, totals, grid, legend, then the Day's list. Portrait always stacks, its cells shrinking
  // rather than switching to columns too narrow for the totals and buttons. Landscape (Desk) stacks only when the
  // grid fits 6 minimum cells plus one Expense row, else it uses two columns. The check counts 6 week rows so a
  // month starting late in the week cannot flip the layout.
  int y = l.navY + l.navH + gap;
  const int stackedTotalsY = y;
  y += l.totalsH + gap;
  const int stackedWeekdayY = y;
  y += l.weekdayH;
  constexpr int kMaxWeekRows = 6;
  const int below = l.legendH + gap * 2 + 2 + l.headingH + l.rowH;  // 2: the rule above the heading (headingY)
  const bool landscape = pageWidth > pageHeight;
  l.sideBySide = landscape && l.listBottom - y - below < kMaxWeekRows * minCell;
  l.collapsed = weekCollapsed && !l.sideBySide;
  cal.setWeekOnly(l.collapsed);

  if (!l.sideBySide) {
    l.navLeft = l.left;
    l.navWidth = l.width;
    l.totalsX = l.left;
    l.totalsW = l.width;
    l.totalsY = stackedTotalsY;
    l.todayX = l.left + l.width * 2 / 5;
    l.addW = std::max(l.width / 4, 96);
    l.addX = l.left + l.width - l.addW;
    l.addY = l.totalsY;
    l.addH = l.totalsH;
    l.weekdayY = stackedWeekdayY;
    l.legendX = l.left;
    // Cells are sized for 6 week rows. The paging line needs its height below the list's rows: a month of fewer rows
    // has the unused rows' height for it, a 6-row month gives the grid up the rest. A collapsed week has room to spare.
    const int room = l.listBottom - y - below;
    const int spare = (kMaxWeekRows - cal.rows()) * std::min(l.width / 7, room / kMaxWeekRows);
    const int shrink = l.collapsed ? 0 : std::max(0, l.pagingH - spare);
    const int gridRoom = landscape ? std::max(room - shrink, std::min(room, kMaxWeekRows * minCell)) : room - shrink;
    cal.layout(l.left, l.width, y, gridRoom, (landscape || l.collapsed) ? minCell : lh + 8);
    const int gridBottom = y + cal.shownRows() * cal.cellH();
    y = gridBottom + gap;
    if (!l.collapsed) {
      l.legendY = y;
      y += l.legendH + gap;
      // The Summary link at the right of the legend row.
      l.summaryX = l.left + l.width / 2;
      l.summaryW = l.width / 2;
      l.summaryY = l.legendY - 4;
      l.summaryH = l.legendH + 8;
    }
    l.listX = l.left;
    l.listW = l.width;
    l.ruleY = y;
    l.toggleAbove = l.collapsed ? gridBottom : l.summaryY + l.summaryH;
  } else {
    // Left: the month row, the grid and the legend. Right: the totals, Add and Summary, then the Day's list.
    const int columnGap = gap * 3;
    const int leftW = l.width * 11 / 20;
    const int rightX = l.left + leftW + columnGap;
    const int rightW = l.width - leftW - columnGap;
    l.navLeft = l.left;
    l.navWidth = leftW;
    l.weekdayY = l.navY + l.navH + gap;
    const int gridTop = l.weekdayY + l.weekdayH;
    l.legendX = l.left;
    cal.layout(l.left, leftW, gridTop, l.listBottom - gridTop - l.legendH - gap, lh + 4);
    l.legendY = gridTop + cal.rows() * cal.cellH() + gap;
    l.totalsX = rightX;
    l.totalsW = rightW;
    l.totalsY = l.navY;
    l.todayX = rightX + rightW / 2;
    l.addY = l.totalsY + l.totalsH + gap;
    l.addH = l.totalsH;
    l.addW = (rightW - gap) / 2;
    l.addX = rightX;
    l.summaryX = rightX + l.addW + gap;
    l.summaryY = l.addY;
    l.summaryW = l.addW;
    l.summaryH = l.addH;
    l.listX = rightX;
    l.listW = rightW;
    l.ruleY = l.addY + l.addH + gap;
  }
  l.headingY = l.ruleY + 2;
  l.listY = l.headingY + l.headingH;
  if (l.sideBySide) {
    l.toggleW = 0;
  } else {
    // At least 44 px high where it fits: it reaches up into the gap above the heading, never over the grid, Summary
    // or the first row.
    l.toggleX = l.listX + l.listW - l.toggleW;
    l.toggleY = std::max(l.toggleAbove, l.listY - std::max(l.toggleW, l.headingH));
    l.toggleH = l.listY - l.toggleY;
  }
  return l;
}

int ExpensesActivity::rowsPerPage(const Layout& l, const int count) const {
  return expenses::rowsPerPage(count, l.listBottom - l.listY, l.rowH, l.pagingH);
}

expenses::ExpensePage ExpensesActivity::page(const Layout& l, const int count) const {
  return expenses::pageAt(count, rowsPerPage(l, count), firstRow);
}

bool ExpensesActivity::turnPage(const int delta, const bool wrap) {
  const int count = dayCount();
  const Layout l = layout();
  const expenses::ExpensePage current = page(l, count);
  if (!current.paged || current.shown == 0) return false;
  const expenses::ExpensePage next = expenses::stepPage(count, rowsPerPage(l, count), firstRow, delta, wrap);
  if (next.first == current.first) return false;
  firstRow = next.first;
  if (rowSel >= 0) rowSel = next.first;  // button focus stays on a row that is drawn
  revealedRow = -1;
  closeRouting();  // the rows the table indexes changed
  return true;
}

// Button focus walks Add, Summary (not while collapsed), then the Day's Expenses (a position of -1 is none).
void ExpensesActivity::moveRow(const int delta) {
  {
    RenderLock lock(*this);  // layout() writes the shared calendar grid, and the rows are the render task's too
    const int count = dayCount();
    const Layout l = layout();
    const int lead = l.collapsed ? 1 : 2;  // Add, and Summary unless the calendar is collapsed
    const int total = lead + count;
    revealedRow = -1;
    const int current = rowSel >= 0 ? rowSel + lead : (focusAction > 0 ? focusAction - 1 : -1);
    const int next = current < 0 ? (delta > 0 ? 0 : total - 1) : std::clamp(current + delta, 0, total - 1);
    focusAction = next < lead ? next + 1 : 0;
    rowSel = next >= lead ? next - lead : -1;
    if (rowSel >= 0) {
      firstRow = expenses::pageAt(count, rowsPerPage(l, count), rowSel).first;  // the page holding the focused row
      closeRouting();                                                           // the rows the table indexes scrolled
    }
  }
  requestUpdate();
}

bool ExpensesActivity::setWeekCollapsed(const bool on) {
  {
    RenderLock lock(*this);  // layout() writes the shared calendar grid
    if (weekCollapsed == on || layout().sideBySide) return false;
    weekCollapsed = on;
    closeRouting();  // the controls the table holds are the other geometry's
    revealedRow = -1;
    if (on && focusAction == 2) focusAction = 0;  // Summary is hidden: Confirm must not open it
    // The pages change size: keep the page that holds the focused row (or the first one drawn).
    const Layout l = layout();
    const int count = dayCount();
    firstRow = expenses::pageAt(count, rowsPerPage(l, count), rowSel >= 0 ? rowSel : firstRow).first;
  }
  requestUpdate();
  return true;
}

int ExpensesActivity::rowAt(const Layout& l, const int x, const int y) const {
  const int count = dayCount();
  if (count == 0 || x < l.listX || x >= l.listX + l.listW || y < l.listY || y >= l.listBottom) return -1;
  const int slot = (y - l.listY) / l.rowH;
  const expenses::ExpensePage p = page(l, count);
  if (slot >= p.shown) return -1;
  return p.first + slot;
}

int ExpensesActivity::revealWidth(const Layout& l) const { return std::max(l.rowH, 72); }

void ExpensesActivity::closeReveal() {
  bool was = false;
  {
    RenderLock lock(*this);
    was = revealedRow >= 0;
    revealedRow = -1;
  }
  if (was) requestUpdate();
}

#if FREEINK_CAP_TOUCH
bool ExpensesActivity::handleSwipe() {
  if (!mappedInput.hasTouch() || !day.valid || viewYear == 0) return false;
  int x = 0;
  int y = 0;
  const auto swipe = mappedInput.wasSwipe(&x, &y);
  if (swipe == MappedInputManager::SwipeDir::None) return false;
  if (swipe == MappedInputManager::SwipeDir::Up || swipe == MappedInputManager::SwipeDir::Down) {
    // An open swipe button closes first; otherwise a page turn (no wrap), as in UiListActivity.
    if (revealedRow >= 0) {
      closeReveal();
      return true;
    }
    if (dayRolledOver()) return true;
    bool turned = false;
    {
      RenderLock lock(*this);
      turned = turnPage(swipe == MappedInputManager::SwipeDir::Up ? 1 : -1, /*wrap=*/false);
    }
    if (turned) requestUpdate();
    return turned;
  }
  if (swipe == MappedInputManager::SwipeDir::Left) {
    if (dayRolledOver()) return true;
    int n = -1;
    {
      RenderLock lock(*this);  // layout() and the row lookup under one lock
      n = rowAt(layout(), x, y);
      if (n >= 0) revealedRow = n;
    }
    if (n < 0) return false;
    requestUpdate();
    return true;
  }
  // A right swipe only closes a revealed button. Otherwise it is the shared Back gesture: leave it for the Back
  // branch of loop().
  if (swipe == MappedInputManager::SwipeDir::Right && revealedRow >= 0) {
    closeReveal();
    return true;
  }
  closeReveal();
  return false;
}
#endif

void ExpensesActivity::openRow(const int n) {
  const expenses::Expense* row = nthOfDay(n);
  if (row == nullptr) return;
  const std::string title = expenses::formatAmount(row->amount, expenses::currencyOf(*row)) + "  " +
                            expenses::displayCategory(std::string_view(row->category.data(), row->category.size()));
  showExpenseMenu(expenses::withoutText(*row), title);  // a copy: the menu outlives a reload
}

void ExpensesActivity::goToDay(const int64_t target) {
  int y = 0, m = 0, dom = 0;
  tasks::civilOfDay(target, y, m, dom);
  if (y != viewYear || m != viewMonth) {
    reload(y, m, target);  // the month and the Day show once the month is loaded
  } else {
    RenderLock lock(*this);
    closeRouting();  // the Day's rows change
    selectedDay = target;
    cal.select(dom);
    rowSel = -1;
    firstRow = 0;
    revealedRow = -1;
    refreshTexts();
  }
  requestUpdate();
}

void ExpensesActivity::moveMonth(const int delta) {
  if (!day.valid || viewYear == 0) return;
  int y = viewYear;
  int m = viewMonth;
  if (!expenses::shiftViewedMonth(y, m, delta, day.today)) return;  // nothing after this month
  reload(y, m, expenses::dayForMonth(y, m, day.today));
  requestUpdate();
}

void ExpensesActivity::onAdd() {
  if (dayRolledOver()) return;
  if (!day.valid) {
    showMessage(StrId::STR_TASKS_SET_CLOCK_FIRST);
    return;
  }
  openEntry();
}

void ExpensesActivity::openSummary() {
  auto summary = makeUniqueNoThrow<ExpenseSummaryActivity>(renderer, mappedInput, viewYear, viewMonth);
  if (!summary) {
    LOG_ERR("EXPE", "OOM: summary screen");
    showMessage(StrId::STR_EXPENSES_NO_MEMORY);
    return;
  }
  startActivityForResult(std::move(summary), [](const ActivityResult&) {});
}

void ExpensesActivity::onTouch(const fui::ActionEvent& event, const fui::InputSnapshot& snap) {
  if (dayRolledOver()) return;  // the screen moved under the finger: redraw first, ignore this tap
  if (!day.valid || viewYear == 0) return;
  if (revealedRow >= 0) {
    // A tap anywhere but the revealed button only closes it; a long-press closes it and goes on.
    const bool onButton = event.action == ACTION_REVEAL;
    closeReveal();
    if (!onButton && !event.longPress) return;
  }
  switch (event.action) {
    case ACTION_MONTH:
      moveMonth(event.value);
      return;
    case ACTION_ADD:
      onAdd();
      return;
    case ACTION_SUMMARY:
      openSummary();
      return;
    case ACTION_GRID: {
      // The grid is one control; the Day comes from the shared calendar's own hit-test, under the render lock
      // that guards its geometry.
      int dom = 0;
      int64_t tapped = 0;
      {
        RenderLock lock(*this);
        dom = cal.dayAt(snap.touchX, snap.touchY);
        if (dom != 0) tapped = cal.dayOf(dom);
      }
      // A future Day cannot be selected: the calendar's own selection only follows goToDay(), so a rejected tap
      // leaves the outline where the heading and the list still are.
      if (dom != 0 && tapped <= day.today) goToDay(tapped);
      return;
    }
    case ACTION_ROW:
    case ACTION_REVEAL:
      openRow(event.value);
      return;
    case ACTION_TOGGLE:
      setWeekCollapsed(!weekCollapsed);
      return;
    case ACTION_COLLAPSE:
      setWeekCollapsed(true);
      return;
    case ACTION_MORE_ROWS: {
      // The "+N more" line: the next page of Expenses, wrapping round to the first.
      {
        RenderLock lock(*this);
        if (!turnPage(1, /*wrap=*/true)) return;
      }
      requestUpdate();
      return;
    }
    default:
      return;
  }
}

void ExpensesActivity::loop() {
  if (optionPopup.handleInput(mappedInput, [this] { requestUpdate(); })) return;
  const auto touch = routeTouch(mappedInput, /*withLongPress=*/true);
  if (touch.routed) {
    if (app.invalidated()) requestUpdate();
    if (touch) {
      onTouch(touch.event, touch.snap);
      return;
    }
    // A tap off every control only closes a revealed button.
    if (revealedRow >= 0 && touch.snap.touchReleased && touch.snap.touchX >= 0) {
      closeReveal();
      return;
    }
  }
#if FREEINK_CAP_TOUCH
  if (handleSwipe()) return;
#endif
  if (mappedInput.wasPressed(MappedInputManager::Button::Back)) {
    if (revealedRow >= 0) {
      closeReveal();
      return;
    }
    if (setWeekCollapsed(false)) return;  // a second Back leaves
    finish();
    return;
  }
  if (mappedInput.wasPressed(MappedInputManager::Button::Left)) {
    if (!dayRolledOver() && day.valid && viewYear != 0) {
      const int64_t next = expenses::stepDay(selectedDay, -1, day.today);
      if (next != selectedDay) goToDay(next);
    }
    return;
  }
  if (mappedInput.wasPressed(MappedInputManager::Button::Right)) {
    if (!dayRolledOver() && day.valid && viewYear != 0) {
      const int64_t next = expenses::stepDay(selectedDay, 1, day.today);
      if (next != selectedDay) goToDay(next);
    }
    return;
  }
  if (mappedInput.wasPressed(MappedInputManager::Button::NavPrevious)) {
    moveRow(-1);
    return;
  }
  if (mappedInput.wasPressed(MappedInputManager::Button::NavNext)) {
    moveRow(1);
    return;
  }
  if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
    if (dayRolledOver() || !day.valid) return;
    if (focusAction == 1) {
      onAdd();
    } else if (focusAction == 2) {
      openSummary();
    } else {
      int row = rowSel;
      if (row < 0) {
        // No focus: the first row drawn. firstRow can sit inside a page when the rows per page grew (a deletion).
        RenderLock lock(*this);  // layout() writes the shared calendar grid
        row = page(layout(), dayCount()).first;
      }
      openRow(row);
    }
    return;
  }
}

void ExpensesActivity::showMessage(StrId message) {
  showExpenseMessage(optionPopup, message);
  requestUpdate();
}

void ExpensesActivity::openEntry() {
  // A new Expense starts on the selected Day (the entry screen's own Day choice can still change it).
  // It is passed as a Day, not as days before Today, so the entry screen keeps it across midnight.
  // A Day outside the add window is refused here: the entry screen would otherwise save on Today instead.
  if (!day.valid || selectedDay > day.today || expenses::checkDay(selectedDay, day.today) != expenses::DayCheck::Ok) {
    showMessage(StrId::STR_EXPENSES_BAD_DAY);
    return;
  }
  const std::optional<int64_t> startDay = selectedDay;
  auto entry = makeUniqueNoThrow<ExpenseEntryActivity>(renderer, mappedInput, ExpenseEntryActivity::Mode::Add, nullptr,
                                                       startDay);
  if (!entry) {
    LOG_ERR("EXPE", "OOM: entry screen");
    showMessage(StrId::STR_EXPENSES_NO_MEMORY);
    return;
  }
  startActivityForResult(std::move(entry), [this](const ActivityResult& result) {
    if (!result.isCancelled) reload();  // a saved Expense shows at once
  });
}

void ExpensesActivity::showResult(expenses::ExpenseLog::Result result) {
  using Result = expenses::ExpenseLog::Result;
  switch (result) {
    case Result::Ok:
      return;
    case Result::NoClock:
      showMessage(StrId::STR_TASKS_SET_CLOCK_FIRST);
      return;
    case Result::BadDay:
      showMessage(StrId::STR_EXPENSES_BAD_DAY);
      return;
    case Result::OutOfMemory:
      showMessage(StrId::STR_EXPENSES_NO_MEMORY);
      return;
    case Result::BadAmount:
    case Result::BadCurrency:
    case Result::BadCategory:
    case Result::NewerSchema:
    case Result::TooLarge:
    case Result::IoError:
    case Result::NotFound:
      showMessage(StrId::STR_EXPENSES_SAVE_FAILED);
      return;
  }
}

const expenses::Expense* ExpensesActivity::findExpense(const expenses::Expense& expense) const {
  const auto it = std::find_if(month.items.begin(), month.items.end(),
                               [&](const expenses::Expense& e) { return std::string_view(e.id) == expense.id; });
  return it == month.items.end() ? nullptr : &*it;
}

std::string ExpensesActivity::noteOf(const expenses::Expense& expense) const {
  const expenses::Expense* found = findExpense(expense);
  return found ? std::string(found->note.data(), found->note.size()) : std::string();
}

std::string ExpensesActivity::categoryOf(const expenses::Expense& expense) const {
  const expenses::Expense* found = findExpense(expense);
  return found ? std::string(found->category.data(), found->category.size()) : std::string();
}

void ExpensesActivity::showExpenseMenu(const expenses::Expense& expense, const std::string& title) {
  refreshClock();
  if (!day.valid) {
    showMessage(StrId::STR_TASKS_SET_CLOCK_FIRST);
    return;
  }
  const std::string amount = tr(STR_EXPENSES_AMOUNT);
  const std::string category = tr(STR_EXPENSES_CATEGORY);
  const std::string note = tr(STR_EXPENSES_NOTE);
  const std::string dayLabel = tr(STR_EXPENSES_DAY);
  const std::string del = tr(STR_DELETE);
  const char* options[] = {amount.c_str(), category.c_str(), note.c_str(), dayLabel.c_str(), del.c_str()};
  optionPopup.show(tr(STR_HOME_EXPENSES), title.c_str(), options, 5, 0, [this, expense](int choice) {
    // A popup shown below replaces this callback and its captures; `expense` is used before any such call.
    switch (choice) {
      case 0:
        startEntryEdit(expense, ExpenseEntryActivity::Mode::EditAmount);
        return;
      case 1:
        startEntryEdit(expense, ExpenseEntryActivity::Mode::EditCategory);
        return;
      case 2:
        askNote(expense);
        return;
      case 3: {
        const expenses::Expense copy = expense;
        askExpenseDay(*this, renderer, mappedInput, optionPopup, [this, copy](uint32_t daysBack) {
          refreshClock();
          expenses::ExpenseLog::Edit change;
          change.day = day.today - static_cast<int64_t>(daysBack);
          editWith(copy, change);
        });
        return;
      }
      default:
        askDelete(expense);
        return;
    }
  });
  requestUpdate();
}

void ExpensesActivity::startEntryEdit(const expenses::Expense& expense, ExpenseEntryActivity::Mode mode) {
  auto entry = makeUniqueNoThrow<ExpenseEntryActivity>(renderer, mappedInput, mode, &expense);
  if (!entry) {
    LOG_ERR("EXPE", "OOM: entry screen");
    showMessage(StrId::STR_EXPENSES_NO_MEMORY);
    return;
  }
  startActivityForResult(std::move(entry), [this](const ActivityResult& result) {
    if (!result.isCancelled) reload();
  });
}

// The note picker (also the Entry screen's): past notes of the Expense's Category from this and last month (read now,
// so a corrected note no longer shows), Type... seeded with the current note, and Clear note when one is set. A
// choice saves at once; an empty one clears the note.
void ExpensesActivity::askNote(const expenses::Expense& expense) {
  const std::string current = noteOf(expense);
  const std::string category = categoryOf(expense);
  expenses::MonthExpenses::List recent;
  expenses::RecentNotes notes;
  if (loadRecentExpenses(log, recent)) notes = expenses::recentNotes(recent, category, NotePickerActivity::kMaxNotes);
  auto picker = NotePickerActivity::create(
      renderer, mappedInput,
      category.empty() ? std::string(tr(STR_EXPENSES_NOTE)) : expenses::displayCategory(category), notes,
      current.empty() ? std::nullopt : std::optional<StrId>(StrId::STR_EXPENSES_CLEAR_NOTE), current);
  if (!picker) {
    showMessage(StrId::STR_EXPENSES_NO_MEMORY);
    return;
  }
  const expenses::Expense copy = expense;
  startActivityForResult(std::move(picker), [this, copy](const ActivityResult& result) {
    if (result.isCancelled) return;
    expenses::ExpenseLog::Edit change;
    change.note = std::get<KeyboardResult>(result.data).text;
    editWith(copy, change);
  });
}

void ExpensesActivity::askDelete(const expenses::Expense& expense) {
  const std::string del = tr(STR_DELETE);
  const std::string cancel = tr(STR_CANCEL);
  const char* options[] = {del.c_str(), cancel.c_str()};
  const expenses::Expense copy = expense;
  optionPopup.showMessage("", tr(STR_EXPENSES_DELETE_ASK), options, 2, 1, [this, copy](int choice) {
    if (choice != 0) return;
    refreshClock();
    const auto result = log.remove(day, copy);
    reload();
    requestUpdate();
    showResult(result);
  });
  requestUpdate();
}

void ExpensesActivity::editWith(const expenses::Expense& expense, const expenses::ExpenseLog::Edit& change) {
  refreshClock();
  const auto result = log.edit(day, expense, change);
  // The check decides whether the Expense is on a new Day (other edits stay on their Day and tick nothing).
  if (result == expenses::ExpenseLog::Result::Ok) {
    habitlinker::onExpenseSaved(change.day.value_or(expense.day), expense.day);
  }
  reload();  // a moved Expense leaves this month at once
  requestUpdate();
  showResult(result);
}

void ExpensesActivity::render(RenderLock&&) {
  if (optionPopup.processRender(renderer, mappedInput)) return;
  renderer.clearScreen();
  const auto& metrics = UITheme::getInstance().getMetrics();
  GUI.drawHeader(renderer, Rect{0, metrics.topPadding, renderer.getScreenWidth(), metrics.headerHeight},
                 tr(STR_HOME_EXPENSES), nullptr);
  renderUi();  // buildScreen(): the content and its hit controls
  if (!day.valid || viewYear == 0) {
    const auto labels = mappedInput.mapLabels(tr(STR_BACK), "", "", "");
    GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
  } else {
    const auto labels =
        mappedInput.mapLabels(tr(STR_BACK), tr(STR_SELECT), tr(STR_EXPENSES_DAY_PREV), tr(STR_EXPENSES_DAY_NEXT));
    GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
  }
  renderer.displayBuffer();  // default (fast) refresh: a tap never forces a full-screen refresh
}

// Runs inside render() (the render lock is held): draws with the renderer and publishes the hit controls.
void ExpensesActivity::buildScreen(UiScreen& screen) {
  const int lh = renderer.getLineHeight(UI_10_FONT_ID);
  const int sh = renderer.getLineHeight(SMALL_FONT_ID);
  const Layout l = layout();

  if (!day.valid || viewYear == 0) {
    if (!day.valid) {
      char message[96];
      flyleafstyle::fitInto(renderer, UI_10_FONT_ID, EpdFontFamily::REGULAR, tr(STR_TASKS_SET_CLOCK_FIRST), l.width,
                            message, sizeof(message));
      renderer.drawText(UI_10_FONT_ID, l.left, l.navY, message, true, EpdFontFamily::REGULAR);
    }
    return;
  }

  auto& frame = screen.frame();
  // Later controls win a touch. Boxes with no area are skipped.
  const auto publish = [&frame](const int x, const int y, const int w, const int h, const fui::ActionId action,
                                const int value, const uint16_t mask) {
    if (w <= 0 || h <= 0) return;
    frame.hit(fui::makeRect(x, y, w, h), action, static_cast<int16_t>(value), mask);
  };
  const uint16_t kTap = fui::InputTouch;
  const uint16_t kTapOrHold = static_cast<uint16_t>(fui::InputTouch | fui::InputLongPress);

  int nowYear = 0, nowMonth = 0, nowDom = 0;
  tasks::civilOfDay(day.today, nowYear, nowMonth, nowDom);
  const bool viewingNow = viewYear == nowYear && viewMonth == nowMonth;

  // Month row: "<"  December 2026  ">"
  monthnav::draw(renderer, {l.navLeft, l.navWidth, l.navY, l.navH, l.arrowW}, viewYear, viewMonth, !viewingNow,
                 /*rounded=*/true);
  publish(l.navLeft, l.navY, l.arrowW, l.navH, ACTION_MONTH, -1, kTap);
  if (!viewingNow) publish(l.navLeft + l.navWidth - l.arrowW, l.navY, l.arrowW, l.navH, ACTION_MONTH, 1, kTap);

  // Totals: Month, Today (only while this month is shown), and the Add button.
  {
    const int amountY = l.totalsY + sh + 4;
    const int rightEdge = l.totalsX + l.totalsW;
    // Stacked, the Add button sits at the right of this row; side by side it has a row of its own.
    const int stop = l.sideBySide ? rightEdge : l.addX;
    // The totals and the heading are cut to their width only when a width (or the text) changed.
    const int monthW = (viewingNow ? l.todayX : stop) - l.totalsX - 8;
    const int todayW = stop - l.todayX - 8;
    const int totalW = renderer.getTextWidth(UI_10_FONT_ID, text.dayTotal, EpdFontFamily::BOLD);
    const int headingW = l.listW - l.toggleW - totalW - 8;
    if (!fitted.valid || fitted.monthW != monthW || fitted.todayW != todayW || fitted.headingW != headingW) {
      flyleafstyle::fitInto(renderer, UI_10_FONT_ID, EpdFontFamily::BOLD, text.monthTotal, monthW, fitted.month,
                            sizeof(fitted.month));
      flyleafstyle::fitInto(renderer, UI_10_FONT_ID, EpdFontFamily::BOLD, text.todayTotal, todayW, fitted.today,
                            sizeof(fitted.today));
      flyleafstyle::fitInto(renderer, SMALL_FONT_ID, EpdFontFamily::REGULAR, text.monthLabel, monthW, fitted.monthLabel,
                            sizeof(fitted.monthLabel));
      flyleafstyle::fitInto(renderer, UI_10_FONT_ID, EpdFontFamily::BOLD, text.heading, headingW, fitted.heading,
                            sizeof(fitted.heading));
      fitted.monthW = monthW;
      fitted.todayW = todayW;
      fitted.headingW = headingW;
      fitted.valid = true;
    }
    flyleafstyle::labelValue(renderer, l.totalsX, l.totalsY, amountY, fitted.monthLabel, fitted.month);
    if (viewingNow) {
      flyleafstyle::labelValue(renderer, l.todayX, l.totalsY, amountY, tr(STR_TASKS_TODAY), fitted.today);
    }
    flyleafstyle::primaryButton(renderer, l.addX, l.addY, l.addW, l.addH, tr(STR_EXPENSES_ADD_BUTTON),
                                focusAction == 1);
    publish(l.addX, l.addY, l.addW, l.addH, ACTION_ADD, 0, kTap);
  }

  // Calendar: weekday letters, then one cell per Day.
  for (int c = 0; c < 7; ++c) {
    char wd[8];
    listItem(tr(STR_HABITS_WEEKDAYS), calendar::weekdayAt(c, cal.weekStart()), wd, sizeof(wd));
    drawCentered(renderer, SMALL_FONT_ID, cal.gridX() + c * cal.cellW(), l.weekdayY, cal.cellW(), l.weekdayH, wd, true,
                 EpdFontFamily::BOLD);
  }
  publish(cal.gridX(), cal.gridY(), cal.cellW() * 7, cal.cellH() * cal.shownRows(), ACTION_GRID, 0, kTap);
  const int64_t biggest = spend.biggest();
  cal.forEachCell([&](const int dom, const int64_t d, const calendar::CellRect& r) {
    const int64_t amount = spend.on(dom);
    const int level = expenses::shadeLevel(amount, biggest);
    const bool future = d > day.today;
    const int bx = r.x + 3;
    const int by = r.y + 3;
    const int bw = r.w - 6;
    const int bh = r.h - 6;
    // The number's band: digits have no descenders, so the ascender (not the full line) plus a little air.
    const int numberH = renderer.getFontAscenderSize(UI_10_FONT_ID) + 4;
    // Desk's short cells cannot stack the number over the amount: they put both on one line (number left, amount
    // right) and drop the amount when the two do not fit side by side.
    const bool cramped = bh < numberH + sh + 2;
    if (level == 3) {
      renderer.fillRoundedRect(bx, by, bw, bh, 6, Color::Black);
    } else if (level > 0) {
      if (cramped) {
        fillShade(renderer, bx + 2, by + 2, bw - 4, bh - 4, level);
      } else {
        fillShade(renderer, bx + 2, by + numberH, bw - 4, bh - numberH - 2, level);
      }
    }
    const bool ink = level != 3;  // white on a black Day
    char number[8];
    snprintf(number, sizeof(number), "%d", dom);
    // Future Days are lighter: a smaller, regular number (the renderer has no gray text).
    const int numberFont = (future || cramped) ? SMALL_FONT_ID : UI_10_FONT_ID;
    const EpdFontFamily::Style numberStyle = future ? EpdFontFamily::REGULAR : EpdFontFamily::BOLD;
    const int tw = renderer.getTextWidth(numberFont, number, numberStyle);
    const char* label = text.cell[dom < 32 ? dom : 0];
    const bool hasLabel = amount > 0 && label[0] != '\0';
    const int lw = hasLabel ? renderer.getTextWidth(SMALL_FONT_ID, label, EpdFontFamily::REGULAR) : 0;
    if (!cramped) {
      // Baseline at the bottom of the band, less 2 px; drawText takes the line top.
      const int numberTop = by + numberH - 2 - renderer.getFontAscenderSize(numberFont);
      renderer.drawText(numberFont, r.x + (r.w - tw) / 2, numberTop, number, ink, numberStyle);
      const int ly = by + bh - sh - 2;
      if (hasLabel && level == 2) {
        renderer.fillRect(r.x + (r.w - lw) / 2 - 2, ly, lw + 4, sh, false);  // readable over the dither
      }
      if (d == day.today) {
        // Today: an underline under its number, white on a black Day. Drawn after the backing, which reaches this
        // row in the shortest cells.
        renderer.drawLine(r.x + (r.w - tw) / 2, by + numberH, r.x + (r.w + tw) / 2, by + numberH, 2, ink);
      }
      if (hasLabel) {
        renderer.drawText(SMALL_FONT_ID, r.x + (r.w - lw) / 2, ly, label, ink, EpdFontFamily::REGULAR);
      }
    } else {
      const int ty = by + (bh - sh) / 2;
      const int nx = bx + 4;
      if (level == 2) renderer.fillRect(nx - 2, ty, tw + 4, sh, false);
      renderer.drawText(numberFont, nx, ty, number, ink, numberStyle);
      if (d == day.today) renderer.drawLine(nx, ty + sh - 1, nx + tw, ty + sh - 1, 2, ink);
      // "1.2M" can be too wide beside the number: fall back to whole millions ("1M") before dropping the amount.
      char compact[12];
      const char* shown = label;
      int sw = lw;
      if (hasLabel && tw + sw + 12 > bw) {
        expenses::compactAmount(amount, compact, decimalsOfCurrency());
        shown = compact;
        sw = renderer.getTextWidth(SMALL_FONT_ID, shown, EpdFontFamily::REGULAR);
      }
      if (hasLabel && tw + sw + 12 <= bw) {
        const int lx = bx + bw - 4 - sw;
        if (level == 2) renderer.fillRect(lx - 2, ty, sw + 4, sh, false);
        renderer.drawText(SMALL_FONT_ID, lx, ty, shown, ink, EpdFontFamily::REGULAR);
      }
    }
    if (dom == cal.selected()) renderer.drawRoundedRect(r.x, r.y, r.w, r.h, 3, 8, true);
  });
  // Legend (less ... more) and the Summary link: not while collapsed.
  if (!l.collapsed) {
    int x = l.legendX;
    const char* less = tr(STR_EXPENSES_LEGEND_LESS);
    renderer.drawText(SMALL_FONT_ID, x, l.legendY, less, true, EpdFontFamily::REGULAR);
    x += renderer.getTextWidth(SMALL_FONT_ID, less, EpdFontFamily::REGULAR) + 8;
    for (int level = 1; level <= 3; ++level) {
      renderer.drawRect(x, l.legendY + 1, 22, sh - 2, true);
      fillShade(renderer, x + 1, l.legendY + 2, 20, sh - 4, level);
      x += 26;
    }
    renderer.drawText(SMALL_FONT_ID, x + 4, l.legendY, tr(STR_EXPENSES_LEGEND_MORE), true, EpdFontFamily::REGULAR);
    const char* summary = tr(STR_EXPENSES_SUMMARY);
    if (l.sideBySide) {
      flyleafstyle::card(renderer, l.summaryX, l.summaryY, l.summaryW, l.summaryH, false,
                         flyleafstyle::kSmallCardRadius);
      drawCentered(renderer, UI_10_FONT_ID, l.summaryX, l.summaryY, l.summaryW, l.summaryH, summary, true,
                   EpdFontFamily::BOLD);
    } else {
      const int sw = renderer.getTextWidth(UI_10_FONT_ID, summary, EpdFontFamily::BOLD);
      renderer.drawText(UI_10_FONT_ID, l.summaryX + l.summaryW - sw, l.legendY - 2, summary, true, EpdFontFamily::BOLD);
    }
    if (focusAction == 2) {
      flyleafstyle::focusRing(renderer, l.summaryX, l.summaryY, l.summaryW, l.summaryH, 2,
                              flyleafstyle::kSmallCardRadius);
    }
  }
  flyleafstyle::sectionRule(renderer, l.listX, l.ruleY, l.listW);

  if (!l.collapsed) publish(l.summaryX, l.summaryY, l.summaryW, l.summaryH, ACTION_SUMMARY, 0, kTap);

  // The selected Day: heading, its total, then its Expenses.
  {
    const int textY = l.headingY + (l.headingH - lh) / 2;
    const int totalW = renderer.getTextWidth(UI_10_FONT_ID, text.dayTotal, EpdFontFamily::BOLD);
    renderer.drawText(UI_10_FONT_ID, l.listX, textY, fitted.heading, true, EpdFontFamily::BOLD);
    renderer.drawText(UI_10_FONT_ID, l.listX + l.listW - l.toggleW - totalW, textY, text.dayTotal, true,
                      EpdFontFamily::BOLD);
    if (l.toggleW > 0) {
      // A chevron (two lines, no glyph): up while the calendar is full (tap to fold it), down while collapsed.
      const int cx = l.toggleX + l.toggleW / 2;
      const int cy = l.headingY + l.headingH / 2;
      const int reach = 7;
      const int tip = l.collapsed ? cy + reach / 2 : cy - reach / 2;
      const int base = l.collapsed ? cy - reach / 2 : cy + reach / 2;
      renderer.drawLine(cx - reach, base, cx, tip, 2, true);
      renderer.drawLine(cx, tip, cx + reach, base, 2, true);
      publish(l.toggleX, l.toggleY, l.toggleW, l.toggleH, ACTION_TOGGLE, 0, kTap);
    }

    const int count = dayCount();
    if (count == 0) {
      renderer.drawText(UI_10_FONT_ID, l.listX, l.listY + 4, tr(STR_EXPENSES_NONE_ON_DAY), true,
                        EpdFontFamily::REGULAR);
    } else {
      const expenses::ExpensePage pg = page(l, count);
      const int shown = pg.shown;
      const int first = pg.first;
      for (int k = 0; k < shown; ++k) {
        const expenses::Expense* e = nthOfDay(first + k);
        if (e == nullptr) break;
        const int rowY = l.listY + k * l.rowH;
        char amountText[40];
        char label[96];
        char fittedLabel[96];
        expenses::formatAmount(amountText, e->amount, expenses::currencyOf(*e));
        snprintf(label, sizeof(label), "%s  %s", amountText,
                 expenses::displayCategory(std::string_view(e->category.data(), e->category.size())).c_str());
        flyleafstyle::fitInto(renderer, UI_10_FONT_ID, EpdFontFamily::REGULAR, label, l.listW, fittedLabel,
                              sizeof(fittedLabel));
        renderer.drawText(UI_10_FONT_ID, l.listX, rowY + 2, fittedLabel, true, EpdFontFamily::REGULAR);
        if (!e->note.empty()) {
          char note[104];
          flyleafstyle::fitInto(renderer, SMALL_FONT_ID, EpdFontFamily::REGULAR, e->note.c_str(), l.listW, note,
                                sizeof(note));
          renderer.drawText(SMALL_FONT_ID, l.listX, rowY + 2 + lh, note, true, EpdFontFamily::REGULAR);
        }
        renderer.drawLine(l.listX, rowY + l.rowH - 1, l.listX + l.listW, rowY + l.rowH - 1, true);
        if (first + k == rowSel) renderer.drawRect(l.listX - 2, rowY, l.listW + 4, l.rowH - 1, 2, true);
        publish(l.listX, rowY, l.listW, l.rowH, ACTION_ROW, first + k, kTapOrHold);
        if (first + k == revealedRow) {
          const int rw = revealWidth(l);
          renderer.fillRect(l.listX + l.listW - rw, rowY, rw, l.rowH - 1, true);
          drawCentered(renderer, UI_10_FONT_ID, l.listX + l.listW - rw, rowY, rw, l.rowH - 1, "...", false,
                       EpdFontFamily::BOLD);
          publish(l.listX + l.listW - rw, rowY, rw, l.rowH - 1, ACTION_REVEAL, first + k, kTap);
        }
      }
      const expenses::PagingLine line = expenses::pagingLine(pg, /*moreFolds=*/!l.sideBySide && !l.collapsed);
      if (line != expenses::PagingLine::None && shown > 0) {
        char more[40];
        if (line == expenses::PagingLine::Position)
          snprintf(more, sizeof(more), tr(STR_EXPENSES_POSITION), static_cast<unsigned>(first + 1),
                   static_cast<unsigned>(first + shown), static_cast<unsigned>(count));
        else
          snprintf(more, sizeof(more), tr(STR_EXPENSES_N_MORE), static_cast<unsigned>(count - shown));
        const int moreY = l.listY + shown * l.rowH;
        renderer.drawText(UI_10_FONT_ID, l.listX, moreY + 3, more, true, EpdFontFamily::BOLD);
        // "+N more" folds the calendar; the position line pages. The touch target reaches down to the list's end.
        const fui::ActionId moreAction = line == expenses::PagingLine::More ? ACTION_COLLAPSE : ACTION_MORE_ROWS;
        publish(l.listX, moreY, l.listW, l.listBottom - moreY, moreAction, 0, kTap);
      }
    }
  }
}
