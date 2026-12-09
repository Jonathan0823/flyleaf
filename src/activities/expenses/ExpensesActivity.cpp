#include "ExpensesActivity.h"

#include <GfxRenderer.h>
#include <I18n.h>
#include <Logging.h>
#include <Memory.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>

#include "ExpenseDayChoice.h"
#include "ExpenseEntryActivity.h"
#include "ExpenseSummaryActivity.h"
#include "MappedInputManager.h"
#include "activities/ActivityManager.h"
#include "activities/util/KeyboardEntryActivity.h"
#include "components/MonthNavRow.h"
#include "components/UITheme.h"
#include "focus/FocusService.h"
#include "fontIds.h"
#include "habits/HabitLinker.h"
#include "records/SdRecordIo.h"
#include "util/LocalUtcOffset.h"
#include "util/TaskDueText.h"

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
    : Activity("Expenses", renderer, mappedInput), log(records::SdRecordIo::instance()) {}

void ExpensesActivity::onEnter() {
  Activity::onEnter();
  reload();  // surfaces a failed read itself
  requestUpdate();
}

void ExpensesActivity::refreshClock() {
  // FocusService::now() is the trusted clock (0 until it is set); localtime_r applies the timezone.
  const int64_t now = FocusService::now();
  const tasks::DayContext fresh = tasks::makeDayContext(now, localUtcOffsetSeconds(now));
  RenderLock lock(*this);
  day = fresh;
}

bool ExpensesActivity::dayRolledOver() {
  const tasks::DayContext drawn = day;
  refreshClock();
  if (!tasks::dayChanged(drawn, day)) return false;
  viewYear = 0;  // a new Day (or the clock was just set): start again on Today
  reload();
  requestUpdate();
  return true;
}

void ExpensesActivity::reload() {
  refreshClock();
  expenses::MonthExpenses fresh;
  bool failed = false;
  if (day.valid) {
    int year = 0, monthNumber = 0, dom = 0;
    tasks::civilOfDay(day.today, year, monthNumber, dom);
    if (viewYear == 0) {
      viewYear = year;
      viewMonth = monthNumber;
      selectedDay = day.today;
      rowSel = -1;
      firstRow = 0;
    }
    // The selected Day must be in the month shown.
    const int64_t first = tasks::dayOfCivil(viewYear, viewMonth, 1);
    if (selectedDay < first || selectedDay >= first + tasks::monthLength(viewYear, viewMonth)) {
      selectedDay = expenses::dayForMonth(viewYear, viewMonth, day.today);
    }
    // A month move cut short by a failure or a power cut is finished first, so no Expense counts twice.
    if (log.resumeMove() != expenses::ExpenseLog::Result::Ok) LOG_ERR("EXPE", "Could not finish a month move");
    failed = !log.load(viewYear, viewMonth, fresh);  // outside the render lock: it reads the card
  }
  {
    RenderLock lock(*this);
    loadFailed = failed;
    month = std::move(fresh);
    if (viewYear != 0) {
      cal.setMonth(viewYear, viewMonth);
      int y = 0, m = 0, dom = 0;
      tasks::civilOfDay(selectedDay, y, m, dom);
      cal.select(dom);
      spend.build(month.items, cal.firstDay(), cal.length());
    }
    const int count = dayCount();
    if (rowSel >= count) rowSel = count - 1;
    if (firstRow >= count) firstRow = 0;
    revealedRow = -1;  // rows may have changed under the button
  }
  if (failed) {
    // Every reload says so: a failed read must not pass for an empty month. A missing file is not a failure.
    LOG_ERR("EXPE", "Could not read the month's expenses");
    showMessage(StrId::STR_EXPENSES_LOAD_FAILED);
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
  l.listBottom = pageHeight - metrics.buttonHintsHeight - gap;
  const int minCell = sh + lh + 4;

  // Stacked (portrait): month row, totals, grid, legend, then the Day's list. It needs the grid at its minimum cell
  // height plus room for two Expenses; when Desk's 480 pixels give less, the two columns below are used instead.
  // The check counts the worst-case 6 week rows, not this month's: the grid's cells are sized for 6 rows anyway
  // (MonthCalendar::layout), and a month that starts late in the week must not flip the screen into two columns.
  int y = l.navY + l.navH + gap;
  const int stackedTotalsY = y;
  y += l.totalsH + gap;
  const int stackedWeekdayY = y;
  y += l.weekdayH;
  constexpr int kMaxWeekRows = 6;
  const int below = l.legendH + gap * 2 + l.headingH + l.rowH * 2;
  l.sideBySide = l.listBottom - y - below < kMaxWeekRows * minCell;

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
    cal.layout(l.left, l.width, y, l.listBottom - y - below, minCell);
    y += cal.rows() * cal.cellH() + gap;
    l.legendY = y;
    y += l.legendH + gap;
    // The Summary link at the right of the legend row.
    l.summaryX = l.left + l.width / 2;
    l.summaryW = l.width / 2;
    l.summaryY = l.legendY - 4;
    l.summaryH = l.legendH + 8;
    l.listX = l.left;
    l.listW = l.width;
    l.ruleY = y;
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
  return l;
}

// How many Expense rows are drawn: all of them when they fit, else one fewer than fit (the last line is "+N more").
// 0 when not even one fits.
int ExpensesActivity::visibleRows(const Layout& l, const int count) const {
  const int fit = std::max(0, (l.listBottom - l.listY) / l.rowH);  // 0 when no row is visible
  if (count <= fit) return count;
  return fit > 1 ? fit - 1 : fit;
}

int ExpensesActivity::firstVisible(const Layout& l, const int count) const {
  const int shown = visibleRows(l, count);
  return std::max(0, std::min(firstRow, count - shown));
}

// Button focus walks Add, Summary, then the Day's Expenses (a position of -1 is none).
void ExpensesActivity::moveRow(const int delta) {
  const int count = dayCount();
  const Layout l = layout();
  const int shown = visibleRows(l, count);
  const int total = 2 + count;
  {
    RenderLock lock(*this);
    revealedRow = -1;
    const int current = rowSel >= 0 ? rowSel + 2 : (focusAction > 0 ? focusAction - 1 : -1);
    const int next = current < 0 ? (delta > 0 ? 0 : total - 1) : std::clamp(current + delta, 0, total - 1);
    focusAction = next < 2 ? next + 1 : 0;
    rowSel = next >= 2 ? next - 2 : -1;
    if (rowSel >= 0) {
      const int first = firstVisible(l, count);
      if (rowSel < first)
        firstRow = rowSel;
      else if (rowSel >= first + shown)
        firstRow = rowSel - shown + 1;
      else
        firstRow = first;
    }
  }
  requestUpdate();
}

int ExpensesActivity::rowAt(const Layout& l, const int x, const int y) const {
  const int count = dayCount();
  if (count == 0 || x < l.listX || x >= l.listX + l.listW || y < l.listY || y >= l.listBottom) return -1;
  const int slot = (y - l.listY) / l.rowH;
  if (slot >= visibleRows(l, count)) return -1;
  return firstVisible(l, count) + slot;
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
bool ExpensesActivity::handleTouchGestures() {
  if (!mappedInput.hasTouch() || !day.valid || viewYear == 0) return false;
  int x = 0;
  int y = 0;
  if (mappedInput.wasScreenLongPress(x, y)) {
    if (dayRolledOver()) return true;
    const int n = rowAt(layout(), x, y);
    closeReveal();
    if (n >= 0) openRow(n);
    return true;
  }
  if (revealedRow >= 0 && mappedInput.wasScreenTapped(x, y)) {
    const Layout l = layout();
    const int n = revealedRow;
    const bool onButton = x >= l.listX + l.listW - revealWidth(l) && rowAt(l, x, y) == n;
    closeReveal();
    if (onButton && !dayRolledOver()) openRow(n);
    return true;
  }
  const auto swipe = mappedInput.wasSwipe(&x, &y);
  if (swipe == MappedInputManager::SwipeDir::None) return false;
  if (swipe == MappedInputManager::SwipeDir::Left) {
    if (dayRolledOver()) return true;
    const int n = rowAt(layout(), x, y);
    if (n < 0) return false;
    {
      RenderLock lock(*this);
      revealedRow = n;
    }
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
  const std::string title =
      expenses::formatRupiah(row->amount) + "  " + std::string(row->category.data(), row->category.size());
  showExpenseMenu(expenses::withoutText(*row), title);  // a copy: the menu outlives a reload
}

void ExpensesActivity::goToDay(const int64_t target) {
  int y = 0, m = 0, dom = 0;
  tasks::civilOfDay(target, y, m, dom);
  if (y != viewYear || m != viewMonth) {
    viewYear = y;
    viewMonth = m;
    selectedDay = target;
    rowSel = -1;
    firstRow = 0;
    reload();
  } else {
    RenderLock lock(*this);
    selectedDay = target;
    cal.select(dom);
    rowSel = -1;
    firstRow = 0;
    revealedRow = -1;
  }
  requestUpdate();
}

void ExpensesActivity::moveMonth(const int delta) {
  if (!day.valid || viewYear == 0) return;
  int y = viewYear;
  int m = viewMonth;
  if (!expenses::shiftViewedMonth(y, m, delta, day.today)) return;  // nothing after this month
  viewYear = y;
  viewMonth = m;
  selectedDay = expenses::dayForMonth(y, m, day.today);
  rowSel = -1;
  firstRow = 0;
  reload();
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

void ExpensesActivity::handleTap(const int x, const int y) {
  if (!day.valid || viewYear == 0) return;
  // layout() places the shared calendar grid, which the render task reads: place it and hit-test under one lock.
  // The lock is released before anything below that takes its own.
  Layout l;
  int dom = 0;
  int64_t tapped = 0;
  {
    RenderLock lock(*this);
    l = layout();
    dom = cal.dayAt(x, y);
    if (dom != 0) tapped = cal.dayOf(dom);
  }
  const auto inside = [&](const int rx, const int ry, const int rw, const int rh) {
    return x >= rx && x < rx + rw && y >= ry && y < ry + rh;
  };
  int delta = 0;
  if (monthnav::hit({l.navLeft, l.navWidth, l.navY, l.navH, l.arrowW}, x, y, delta)) {
    if (delta != 0) moveMonth(delta);
    return;
  }
  if (inside(l.addX, l.addY, l.addW, l.addH)) {
    onAdd();
    return;
  }
  if (inside(l.summaryX, l.summaryY, l.summaryW, l.summaryH)) {
    openSummary();
    return;
  }
  if (dom != 0) {
    // A future Day cannot be selected: the calendar's own selection only follows goToDay(), so a rejected tap
    // leaves the outline where the heading and the list still are.
    if (tapped <= day.today) goToDay(tapped);
    return;
  }
  const int count = dayCount();
  if (count == 0 || x < l.listX || x >= l.listX + l.listW || y < l.listY || y >= l.listBottom) return;
  const int shown = visibleRows(l, count);
  if (shown == 0) return;
  const int first = firstVisible(l, count);
  const int slot = (y - l.listY) / l.rowH;
  if (slot < shown) {
    openRow(first + slot);
  } else if (count > shown && slot == shown) {
    // The "+N more" line: the next page of Expenses, wrapping round to the first.
    RenderLock lock(*this);
    firstRow = first + shown >= count ? 0 : first + shown;
    requestUpdate();
  }
}

void ExpensesActivity::loop() {
  if (optionPopup.handleInput(mappedInput, [this] { requestUpdate(); })) return;
#if FREEINK_CAP_TOUCH
  if (handleTouchGestures()) return;
#endif
  if (mappedInput.wasPressed(MappedInputManager::Button::Back)) {
    if (revealedRow >= 0) {
      closeReveal();
      return;
    }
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
      openRow(rowSel < 0 ? 0 : rowSel);
    }
    return;
  }
  int x = 0;
  int y = 0;
  if (mappedInput.wasScreenTapped(x, y)) {
    if (dayRolledOver()) return;  // the screen moved under the finger: redraw first, ignore this tap
    handleTap(x, y);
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
    case Result::BadCategory:
    case Result::NewerSchema:
    case Result::TooLarge:
    case Result::IoError:
    case Result::NotFound:
      showMessage(StrId::STR_EXPENSES_SAVE_FAILED);
      return;
  }
}

std::string ExpensesActivity::noteOf(const expenses::Expense& expense) const {
  const auto it = std::find_if(month.items.begin(), month.items.end(),
                               [&](const expenses::Expense& e) { return std::string_view(e.id) == expense.id; });
  return it == month.items.end() ? std::string() : std::string(it->note.data(), it->note.size());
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

void ExpensesActivity::askNote(const expenses::Expense& expense) {
  auto keyboard = makeUniqueNoThrow<KeyboardEntryActivity>(renderer, mappedInput, tr(STR_EXPENSES_NOTE),
                                                           noteOf(expense), expenses::kMaxNoteBytes, InputType::Text);
  if (!keyboard) {
    LOG_ERR("EXPE", "OOM: keyboard");
    showMessage(StrId::STR_EXPENSES_NO_MEMORY);
    return;
  }
  const expenses::Expense copy = expense;
  startActivityForResult(std::move(keyboard), [this, copy](const ActivityResult& result) {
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
  // An Expense moved onto a Day ticks the Habits linked to Expenses (other edits stay on their Day).
  if (result == expenses::ExpenseLog::Result::Ok && change.day) habitlinker::onExpenseSaved(*change.day);
  reload();  // a moved Expense leaves this month at once
  requestUpdate();
  showResult(result);
}

void ExpensesActivity::render(RenderLock&&) {
  if (optionPopup.processRender(renderer, mappedInput)) return;
  renderer.clearScreen();
  const auto& metrics = UITheme::getInstance().getMetrics();
  const int pageWidth = renderer.getScreenWidth();
  const int lh = renderer.getLineHeight(UI_10_FONT_ID);
  const int sh = renderer.getLineHeight(SMALL_FONT_ID);
  GUI.drawHeader(renderer, Rect{0, metrics.topPadding, pageWidth, metrics.headerHeight}, tr(STR_HOME_EXPENSES),
                 nullptr);
  const Layout l = layout();

  if (!day.valid || viewYear == 0) {
    if (!day.valid) {
      const std::string fitted =
          renderer.truncatedText(UI_10_FONT_ID, tr(STR_TASKS_SET_CLOCK_FIRST), l.width, EpdFontFamily::REGULAR);
      renderer.drawText(UI_10_FONT_ID, l.left, l.navY, fitted.c_str(), true, EpdFontFamily::REGULAR);
    }
    const auto labels = mappedInput.mapLabels(tr(STR_BACK), "", "", "");
    GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
    renderer.displayBuffer();
    return;
  }

  int nowYear = 0, nowMonth = 0, nowDom = 0;
  tasks::civilOfDay(day.today, nowYear, nowMonth, nowDom);
  const bool viewingNow = viewYear == nowYear && viewMonth == nowMonth;

  // Month row: "<"  December 2026  ">"
  monthnav::draw(renderer, {l.navLeft, l.navWidth, l.navY, l.navH, l.arrowW}, viewYear, viewMonth, !viewingNow,
                 /*rounded=*/true);

  // Totals: Month, Today (only while this month is shown), and the Add button.
  {
    const int amountY = l.totalsY + sh + 4;
    const int rightEdge = l.totalsX + l.totalsW;
    // Stacked, the Add button sits at the right of this row; side by side it has a row of its own.
    const int stop = l.sideBySide ? rightEdge : l.addX;
    renderer.drawText(SMALL_FONT_ID, l.totalsX, l.totalsY, tr(STR_EXPENSES_MONTH), true, EpdFontFamily::REGULAR);
    const std::string monthText =
        renderer.truncatedText(UI_10_FONT_ID, expenses::formatRupiah(month.total()).c_str(),
                               (viewingNow ? l.todayX : stop) - l.totalsX - 8, EpdFontFamily::BOLD);
    renderer.drawText(UI_10_FONT_ID, l.totalsX, amountY, monthText.c_str(), true, EpdFontFamily::BOLD);
    if (viewingNow) {
      renderer.drawText(SMALL_FONT_ID, l.todayX, l.totalsY, tr(STR_TASKS_TODAY), true, EpdFontFamily::REGULAR);
      const std::string todayText = renderer.truncatedText(
          UI_10_FONT_ID, expenses::formatRupiah(spend.on(nowDom)).c_str(), stop - l.todayX - 8, EpdFontFamily::BOLD);
      renderer.drawText(UI_10_FONT_ID, l.todayX, amountY, todayText.c_str(), true, EpdFontFamily::BOLD);
    }
    renderer.fillRoundedRect(l.addX, l.addY, l.addW, l.addH, 10, Color::Black);
    drawCentered(renderer, UI_10_FONT_ID, l.addX, l.addY, l.addW, l.addH, tr(STR_EXPENSES_ADD_BUTTON), false,
                 EpdFontFamily::BOLD);
    if (focusAction == 1) renderer.drawRoundedRect(l.addX - 3, l.addY - 3, l.addW + 6, l.addH + 6, 2, 12, true);
  }

  // Calendar: weekday letters, then one cell per Day.
  for (int c = 0; c < 7; ++c) {
    char wd[8];
    listItem(tr(STR_HABITS_WEEKDAYS), c, wd, sizeof(wd));
    drawCentered(renderer, SMALL_FONT_ID, cal.gridX() + c * cal.cellW(), l.weekdayY, cal.cellW(), l.weekdayH, wd, true,
                 EpdFontFamily::BOLD);
  }
  const int64_t biggest = spend.biggest();
  cal.forEachCell([&](const int dom, const int64_t d, const calendar::CellRect& r) {
    const int64_t amount = spend.on(dom);
    const int level = expenses::shadeLevel(amount, biggest);
    const bool future = d > day.today;
    const int bx = r.x + 3;
    const int by = r.y + 3;
    const int bw = r.w - 6;
    const int bh = r.h - 6;
    const int numberH = lh + 2;
    if (level == 3) {
      renderer.fillRoundedRect(bx, by, bw, bh, 6, Color::Black);
    } else if (level > 0) {
      fillShade(renderer, bx + 2, by + numberH, bw - 4, bh - numberH - 2, level);
    }
    const bool ink = level != 3;  // white on a black Day
    char number[8];
    snprintf(number, sizeof(number), "%d", dom);
    // Future Days are lighter: a smaller, regular number (the renderer has no gray text).
    const int numberFont = future ? SMALL_FONT_ID : UI_10_FONT_ID;
    const EpdFontFamily::Style numberStyle = future ? EpdFontFamily::REGULAR : EpdFontFamily::BOLD;
    drawCentered(renderer, numberFont, r.x, by, r.w, numberH, number, ink, numberStyle);
    if (d == day.today) {
      // Today: an underline under its number, white on a black Day.
      const int tw = renderer.getTextWidth(numberFont, number, numberStyle);
      renderer.drawLine(r.x + (r.w - tw) / 2, by + numberH, r.x + (r.w + tw) / 2, by + numberH, 2, ink);
    }
    if (amount > 0) {
      const std::string label = expenses::shortAmount(amount);
      const int lw = renderer.getTextWidth(SMALL_FONT_ID, label.c_str(), EpdFontFamily::REGULAR);
      const int ly = by + bh - sh - 2;
      if (level == 2) renderer.fillRect(r.x + (r.w - lw) / 2 - 2, ly, lw + 4, sh, false);  // readable over the dither
      renderer.drawText(SMALL_FONT_ID, r.x + (r.w - lw) / 2, ly, label.c_str(), ink, EpdFontFamily::REGULAR);
    }
    if (dom == cal.selected()) renderer.drawRoundedRect(r.x, r.y, r.w, r.h, 3, 8, true);
  });

  // Legend (less ... more) and the Summary link.
  {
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
      renderer.drawRoundedRect(l.summaryX, l.summaryY, l.summaryW, l.summaryH, 2, 10, true);
      drawCentered(renderer, UI_10_FONT_ID, l.summaryX, l.summaryY, l.summaryW, l.summaryH, summary, true,
                   EpdFontFamily::BOLD);
    } else {
      const int sw = renderer.getTextWidth(UI_10_FONT_ID, summary, EpdFontFamily::BOLD);
      renderer.drawText(UI_10_FONT_ID, l.summaryX + l.summaryW - sw, l.legendY - 2, summary, true, EpdFontFamily::BOLD);
    }
    if (focusAction == 2) {
      renderer.drawRoundedRect(l.summaryX - 2, l.summaryY - 2, l.summaryW + 4, l.summaryH + 4, 2, 10, true);
    }
  }
  renderer.drawLine(l.listX, l.ruleY, l.listX + l.listW, l.ruleY, 2, true);

  // The selected Day: heading, its total, then its Expenses.
  {
    std::string heading = taskDueText(selectedDay, day);
    if (selectedDay == day.today) heading += std::string("  (") + tr(STR_TASKS_TODAY) + ")";
    const std::string totalText = expenses::formatRupiah(month.totalOn(selectedDay));
    const int totalW = renderer.getTextWidth(UI_10_FONT_ID, totalText.c_str(), EpdFontFamily::BOLD);
    const std::string fitted =
        renderer.truncatedText(UI_10_FONT_ID, heading.c_str(), l.listW - totalW - 8, EpdFontFamily::BOLD);
    const int textY = l.headingY + (l.headingH - lh) / 2;
    renderer.drawText(UI_10_FONT_ID, l.listX, textY, fitted.c_str(), true, EpdFontFamily::BOLD);
    renderer.drawText(UI_10_FONT_ID, l.listX + l.listW - totalW, textY, totalText.c_str(), true, EpdFontFamily::BOLD);

    const int count = dayCount();
    if (count == 0) {
      renderer.drawText(UI_10_FONT_ID, l.listX, l.listY + 4, tr(STR_EXPENSES_NONE_ON_DAY), true,
                        EpdFontFamily::REGULAR);
    } else {
      const int shown = visibleRows(l, count);
      const int first = firstVisible(l, count);
      for (int k = 0; k < shown; ++k) {
        const expenses::Expense* e = nthOfDay(first + k);
        if (e == nullptr) break;
        const int rowY = l.listY + k * l.rowH;
        const std::string label =
            expenses::formatRupiah(e->amount) + "  " + std::string(e->category.data(), e->category.size());
        const std::string fittedLabel =
            renderer.truncatedText(UI_10_FONT_ID, label.c_str(), l.listW, EpdFontFamily::REGULAR);
        renderer.drawText(UI_10_FONT_ID, l.listX, rowY + 2, fittedLabel.c_str(), true, EpdFontFamily::REGULAR);
        if (!e->note.empty()) {
          const std::string note =
              renderer.truncatedText(SMALL_FONT_ID, e->note.c_str(), l.listW, EpdFontFamily::REGULAR);
          renderer.drawText(SMALL_FONT_ID, l.listX, rowY + 2 + lh, note.c_str(), true, EpdFontFamily::REGULAR);
        }
        renderer.drawLine(l.listX, rowY + l.rowH - 1, l.listX + l.listW, rowY + l.rowH - 1, true);
        if (first + k == rowSel) renderer.drawRect(l.listX - 2, rowY, l.listW + 4, l.rowH - 1, 2, true);
        if (first + k == revealedRow) {
          const int rw = revealWidth(l);
          renderer.fillRect(l.listX + l.listW - rw, rowY, rw, l.rowH - 1, true);
          drawCentered(renderer, UI_10_FONT_ID, l.listX + l.listW - rw, rowY, rw, l.rowH - 1, "...", false,
                       EpdFontFamily::BOLD);
        }
      }
      if (count > shown && shown > 0) {
        char more[32];
        snprintf(more, sizeof(more), tr(STR_EXPENSES_N_MORE), static_cast<unsigned>(count - shown));
        renderer.drawText(UI_10_FONT_ID, l.listX, l.listY + shown * l.rowH + 4, more, true, EpdFontFamily::BOLD);
      }
    }
  }

  const auto labels =
      mappedInput.mapLabels(tr(STR_BACK), tr(STR_SELECT), tr(STR_EXPENSES_DAY_PREV), tr(STR_EXPENSES_DAY_NEXT));
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
  renderer.displayBuffer();  // default (fast) refresh: a tap never forces a full-screen refresh
}
