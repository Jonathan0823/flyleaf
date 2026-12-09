#include "FlyleafHomeUi.h"

#include <GfxRenderer.h>
#include <HalClock.h>
#include <HalGPIO.h>
#include <HalPowerManager.h>
#include <I18n.h>

#include <algorithm>
#include <cstdio>
#include <ctime>

#ifdef SIMULATOR
#include <SimHalClock.h>
#endif

#include "CrossPointSettings.h"
#include "MappedInputManager.h"
#include "RecentBooksStore.h"
#include "components/StatusBandTapExclusion.h"
#include "components/UITheme.h"
#include "devicemode/DeviceModeService.h"
#include "devicemode/DeviceModeUi.h"
#include "focus/FocusService.h"
#include "fontIds.h"
#include "home/FlyleafHomeIcons.h"
#include "util/BookProgress.h"
#include "util/WallClock.h"

namespace fui = freeink::ui;
using namespace homemodel;

namespace {

constexpr auto BOLD = EpdFontFamily::BOLD;
constexpr fui::ActionId ACTION_HOME = 1;  // every control; the homemodel::Action rides in the event value

// The mockups give text baselines; GfxRenderer::drawText wants the line top.
void textAt(const GfxRenderer& r, const int font, const int x, const int baseline, const char* text,
            const bool black = true, const EpdFontFamily::Style style = EpdFontFamily::REGULAR) {
  r.drawText(font, x, baseline - r.getFontAscenderSize(font), text, black, style);
}

void textCentered(const GfxRenderer& r, const int font, const int cx, const int baseline, const char* text,
                  const bool black = true, const EpdFontFamily::Style style = EpdFontFamily::REGULAR) {
  textAt(r, font, cx - r.getTextWidth(font, text, style) / 2, baseline, text, black, style);
}

void textRight(const GfxRenderer& r, const int font, const int right, const int baseline, const char* text,
               const bool black = true, const EpdFontFamily::Style style = EpdFontFamily::REGULAR) {
  textAt(r, font, right - r.getTextWidth(font, text, style), baseline, text, black, style);
}

void textFitted(const GfxRenderer& r, const int font, const int x, const int baseline, const char* text,
                const int maxWidth, const EpdFontFamily::Style style = EpdFontFamily::REGULAR) {
  const std::string fitted = r.truncatedText(font, text, maxWidth, style);
  textAt(r, font, x, baseline, fitted.c_str(), true, style);
}

const char* weekdayName(const int weekday) {
  static constexpr StrId NAMES[7] = {
      StrId::STR_WEEKDAY_SUNDAY,   StrId::STR_WEEKDAY_MONDAY, StrId::STR_WEEKDAY_TUESDAY, StrId::STR_WEEKDAY_WEDNESDAY,
      StrId::STR_WEEKDAY_THURSDAY, StrId::STR_WEEKDAY_FRIDAY, StrId::STR_WEEKDAY_SATURDAY};
  return I18N.get(NAMES[std::clamp(weekday, 0, 6)]);
}

const char* monthName(const int month) {
  static constexpr StrId NAMES[12] = {StrId::STR_MONTH_JANUARY, StrId::STR_MONTH_FEBRUARY, StrId::STR_MONTH_MARCH,
                                      StrId::STR_MONTH_APRIL,   StrId::STR_MONTH_MAY,      StrId::STR_MONTH_JUNE,
                                      StrId::STR_MONTH_JULY,    StrId::STR_MONTH_AUGUST,   StrId::STR_MONTH_SEPTEMBER,
                                      StrId::STR_MONTH_OCTOBER, StrId::STR_MONTH_NOVEMBER, StrId::STR_MONTH_DECEMBER};
  return I18N.get(NAMES[std::clamp(month, 1, 12) - 1]);
}

const char* tileLabel(const Tile tile, const bool desk) {
  switch (tile) {
    case Tile::Library:
      return tr(STR_LIBRARY);
    case Tile::Files:
      return tr(STR_HOME_FILES);
    case Tile::Connect:
      return tr(STR_HOME_TRANSFER);
    case Tile::Settings:
      return tr(STR_SETTINGS_TITLE);
    case Tile::DeskMode:
      return tr(STR_DESK_MODE);
    case Tile::HandheldMode:
      return desk ? tr(STR_HANDHELD_MODE) : tr(STR_MODE_HANDHELD);
    case Tile::Tasks:
      return tr(STR_TASKS_TODAY);
    case Tile::Expenses:
      return tr(STR_HOME_EXPENSES);
  }
  return "";
}

flyleafhome::Icon tileIcon(const Tile tile) {
  switch (tile) {
    case Tile::Library:
      return flyleafhome::Icon::Library;
    case Tile::Files:
      return flyleafhome::Icon::Files;
    case Tile::Connect:
      return flyleafhome::Icon::Connect;
    case Tile::Settings:
      return flyleafhome::Icon::Settings;
    case Tile::DeskMode:
      return flyleafhome::Icon::Desk;
    case Tile::HandheldMode:
      return flyleafhome::Icon::Handheld;
    case Tile::Tasks:
      return flyleafhome::Icon::Tasks;
    case Tile::Expenses:
      return flyleafhome::Icon::Expenses;
  }
  return flyleafhome::Icon::Library;
}

const char* commandLabel(const PomodoroCommand command) {
  switch (command) {
    case PomodoroCommand::Start:
      return tr(STR_POMODORO_START);
    case PomodoroCommand::Pause:
      return tr(STR_POMODORO_PAUSE);
    case PomodoroCommand::Resume:
      return tr(STR_POMODORO_RESUME);
    case PomodoroCommand::StartBreak:
      return tr(STR_POMODORO_START_BREAK);
    case PomodoroCommand::StartWork:
      return tr(STR_POMODORO_START_WORK);
  }
  return "";
}

// The desk button sits in a column with the book, so Start, Pause and Resume name the timer ("Resume timer"),
// never read as "resume the book". The break and work commands already say what they start.
const char* deskCommandLabel(const PomodoroCommand command) {
  switch (command) {
    case PomodoroCommand::Start:
      return tr(STR_POMODORO_START_TIMER);
    case PomodoroCommand::Pause:
      return tr(STR_POMODORO_PAUSE_TIMER);
    case PomodoroCommand::Resume:
      return tr(STR_POMODORO_RESUME_TIMER);
    case PomodoroCommand::StartBreak:
    case PomodoroCommand::StartWork:
      break;
  }
  return commandLabel(command);
}

// A redraw waits for the battery to move this many percent (the minute tick refreshes it anyway).
constexpr int BATTERY_BUCKET_PERCENT = 5;

constexpr int CARD_RADIUS = HandheldLayout::kCardRadius;
constexpr int BUTTON_RADIUS = HandheldLayout::kButtonRadius;

// ASCII capitals for the desk's small labels; other letters stay as they are.
std::string upper(const char* text) {
  std::string out(text);
  std::transform(out.begin(), out.end(), out.begin(),
                 [](const char c) { return c >= 'a' && c <= 'z' ? static_cast<char>(c - 'a' + 'A') : c; });
  return out;
}

constexpr int8_t TRACKING = 2;  // extra space between the letters of the desk's spaced capitals

// Spaced capitals, as the mockup's date line. One drawText call, so the renderer still resolves right-to-left
// text; plain truncated text when the spaced form does not fit.
void trackedText(const GfxRenderer& r, const int font, const int x, const int baseline, const char* text,
                 const int maxWidth) {
  if (r.getTextAdvanceX(font, text, EpdFontFamily::REGULAR, TRACKING) > maxWidth) {
    textFitted(r, font, x, baseline, text, maxWidth);
    return;
  }
  r.drawText(font, x, baseline - r.getFontAscenderSize(font), text, true, EpdFontFamily::REGULAR,
             BidiUtils::BidiBaseDir::AUTO, TRACKING);
}

uint32_t fnv1a(const char* text, uint32_t hash) {
  hash ^= 2166136261u;
  for (; *text != '\0'; ++text) hash = (hash ^ static_cast<uint8_t>(*text)) * 16777619u;
  return hash;
}

// "11:07" / "11:07 AM" in the user's clock format; empty when the epoch cannot be formatted.
void formatEndTime(char* buf, const size_t size, const int64_t epoch) {
#ifdef SIMULATOR  // the simulator's HalClock has no formatEpoch
  if (!simflyleaf::formatEpoch(buf, size, static_cast<time_t>(epoch), SETTINGS.clockFormat == 1)) buf[0] = '\0';
#else
  if (!HalClock::formatEpoch(buf, size, static_cast<time_t>(epoch), SETTINGS.clockFormat == 1)) buf[0] = '\0';
#endif
}

// Breaks a tile label that does not fit one line at its last space ("Handheld mode").
void splitTileLabel(const GfxRenderer& r, const char* label, const int maxWidth, std::string& first,
                    std::string& second) {
  first = label;
  second.clear();
  if (r.getTextWidth(SMALL_FONT_ID, label) <= maxWidth) return;
  const size_t space = first.rfind(' ');
  if (space == std::string::npos) return;
  second = first.substr(space + 1);
  first.resize(space);
}

// Grays a drawn region by whitening every other pixel (the renderer has no gray ink for strokes and text).
void dimRegion(const GfxRenderer& r, const Box& b) {
  for (int y = b.y; y < b.y + b.h; ++y) {
    for (int x = b.x + ((y + b.x) & 1); x < b.x + b.w; x += 2) r.drawPixel(x, y, false);
  }
}

}  // namespace

FlyleafHomeUi::FlyleafHomeUi(GfxRenderer& renderer) : UiAppHost(renderer), renderer(renderer), coverCache(renderer) {}

void FlyleafHomeUi::begin(const RecentBook* book) {
  // Landscape is desk mode's screen (the only landscape UI); the layout and model follow the screen.
  desk = devicemodeui::isLandscape(renderer);
  if (desk) deskTasks.load();
  hasBook = book != nullptr;
  bookIdentity = 0;
  if (book) {
    title = book->title;
    author = book->author;
    progressPercent = loadBookProgress(book->path);
    bookIdentity = fnv1a(book->path.c_str(), static_cast<uint32_t>(progressPercent + 1));
    // Allocation failure leaves ready() false and the card text-only. The desk Home has no cover.
    if (!desk) coverCache.begin();
    setCoverPath(book->coverBmpPath);
  }
  // The focus order is known before the first paint (the initial selection needs it).
  drawnKey = liveKey();
  drawn = buildModel(gatherInputs(drawnKey.charging));
  resetUi();
  app.on(ACTION_HOME, &FlyleafHomeUi::onAction, this);
  app.setScreen(&FlyleafHomeUi::screenFn, this);
}

void FlyleafHomeUi::onAction(const fui::ActionEvent& event, void* user) {
  auto& self = *static_cast<FlyleafHomeUi*>(user);
  self.pending = static_cast<Action>(event.value);
  self.app.clearTapFlash();
}

Action FlyleafHomeUi::tappedAction(const MappedInputManager& input) {
  pending = Action::None;
  const auto touch = routeTouch(input);
  return touch.snap.touchReleased ? pending : Action::None;
}

void FlyleafHomeUi::screenFn(UiScreen& screen, void* user) { static_cast<FlyleafHomeUi*>(user)->draw(screen); }

HomeModel FlyleafHomeUi::buildModel(const Inputs& in) const { return desk ? buildDesk(in) : buildHandheld(in); }

void FlyleafHomeUi::setCoverPath(const std::string& coverBmpPath) {
  coverCache.invalidate();
  coverPath = coverBmpPath.empty() ? std::string() : UITheme::getCoverThumbPath(coverBmpPath, THUMB_HEIGHT);
}

Inputs FlyleafHomeUi::gatherInputs(const bool charging) const {
  Inputs in;
  in.requestedMode = DEVICE_MODE.requested();
  in.book.present = hasBook;
  in.book.title = title;
  in.book.author = author;
  in.book.progressPercent = progressPercent;
  if (desk) {
    in.todayTaskCount = deskTasks.count();
    for (int i = 0; i < deskTasks.count(); ++i) {
      const DeskTasks::Row& row = deskTasks.row(i);
      in.todayTasks[i] = Inputs::TodayTask{row.title, row.due, row.overdue};
    }
  }

  struct tm local{};
  if (wallclock::localNow(local)) {
    in.time.known = true;
    in.time.hour = local.tm_hour;
    in.time.minute = local.tm_min;
    in.time.year = local.tm_year + 1900;
    in.time.month = local.tm_mon + 1;
    in.time.day = local.tm_mday;
    in.time.weekday = local.tm_wday;
    in.time.use12h = SETTINGS.clockFormat == 1;
  }
  // The Pomodoro keeps the trusted clock, like the Pomodoro screen.
  const int64_t now = FocusService::now();
  in.batteryPercent = static_cast<int>(powerManager.getBatteryPercentage());
  in.charging = charging;

  const FocusSession& session = FOCUS.session();
  in.focus.phase = session.phase();
  in.focus.status = session.status();
  in.focus.remainingSeconds = session.remainingSeconds(now);
  in.focus.workMinutes = session.workMinutes();
  in.focus.breakMinutes = session.breakMinutes();
  in.focus.phaseSeconds = session.phaseLengthSeconds();
  in.focus.clockSet = now != 0;
  in.focus.endEpoch = session.endTime();
  return in;
}

FlyleafHomeUi::LiveKey FlyleafHomeUi::liveKey() const {
  const int64_t now = FocusService::now();
  const FocusSession& session = FOCUS.session();
  LiveKey key;
  struct tm local{};
  if (wallclock::localNow(local)) {
    key.minute = (static_cast<int64_t>(local.tm_year) * 366 + local.tm_yday) * 1440 + local.tm_hour * 60 + local.tm_min;
  }
  key.revision = FOCUS.revision();
  if (session.isRunning()) key.pomodoroMinutes = static_cast<int>((session.remainingSeconds(now) + 59) / 60);
  key.batteryBucket = static_cast<int>(powerManager.getBatteryPercentage()) / BATTERY_BUCKET_PERCENT;
  key.charging = gpio.isUsbConnected();
  key.book = bookIdentity;
  return key;
}

bool FlyleafHomeUi::needsRedraw() const { return !(liveKey() == drawnKey); }

void FlyleafHomeUi::reloadTasksIfDayChanged() {
  if (desk && deskTasks.dayChanged()) {
    // The rows are replaced: drop a held checkbox contact so its release cannot tick another Task. The SDK latch
    // also covers a contact too young to have been routed yet; with no finger down it does nothing.
    gpio.suppressTouchContact();
    closeRouting();
    // The suppressed contact never reports its release, so end the router's discard-until-release state now;
    // otherwise it would swallow the next tap.
    app.touchReleasedUnrouted();
    deskTasks.load();
  }
}

void FlyleafHomeUi::render(const int selected, const bool showSelection) {
  selectedIndex = selected;
  selectionVisible = showSelection;
  renderUi();
  deskTasks.markDrawn();  // the checkboxes just published route to these rows
}

void FlyleafHomeUi::publishControls(UiScreen& screen, const Box& book, const Box& pomodoro, const Box& button,
                                    const int buttonSlop, const std::array<Box, HomeModel::kMaxTiles>& tiles,
                                    const Box& modeTouch) {
  auto& frame = screen.frame();
  // Later controls win a touch, so the button sits above the bar around it. Boxes with no area are skipped.
  const auto publish = [&frame](const Box& box, const Action action) {
    if (box.w <= 0 || box.h <= 0 || action == Action::None) return;
    frame.hit(fui::makeRect(box.x, box.y, box.w, box.h), ACTION_HOME, static_cast<int16_t>(action), fui::InputTouch);
  };
  publish(pomodoro, Action::PomodoroOpen);
  publish(book, drawn.book.action);
  for (int i = 0; i < drawn.tileCount; ++i) publish(tiles[i], drawn.tiles[i].action);
  publish(button.grownBy(buttonSlop), Action::PomodoroPrimary);
  publish(modeTouch, Action::ToggleMode);
  // The mode icon sits in the control center's tap band; keep its taps for the mode toggle.
  StatusBandTapExclusion::set(modeTouch.x, modeTouch.y, modeTouch.w, modeTouch.h);
}

void FlyleafHomeUi::draw(UiScreen& screen) {
  const Rect content = UITheme::getContentArea(renderer);
  const Box area{content.x, content.y, content.width, content.height};
  drawnKey = liveKey();
  drawn = buildModel(gatherInputs(drawnKey.charging));
  // Offsets from the area's edges (the handheld restyle mockup); the desk Home has its own layout.
  static constexpr StatusOffsets HANDHELD_STATUS{CLOCK_42_FONT_ID, 26, 95, SMALL_FONT_ID, 24, 130, 26, 127, 114};
  coverCache.prepare();

  const bool showSelection = selectionVisible;
  const Action selectedAction = showSelection ? drawn.focusAt(selectedIndex) : Action::None;
  if (desk) {
    drawDesk(screen, area, selectedAction);
    return;
  }
  const HandheldLayout layout = computeHandheldLayout(area);
  drawStatusBand(layout.area, HANDHELD_STATUS);
  flyleafhome::drawIcon(renderer, tileIcon(drawn.modeToggle), layout.modeIcon.x, layout.modeIcon.y, true, 50);
  if (selectedAction == Action::ToggleMode) {
    const Box ring = layout.modeIcon.grownBy(6);
    renderer.drawRoundedRect(ring.x, ring.y, ring.w, ring.h, 2, 6, true);
  }
  renderer.fillRect(layout.divider.x, layout.divider.y, layout.divider.w, layout.divider.h, true);
  drawBookCard(layout.bookCard, layout.bookCover, selectedAction == drawn.book.action);
  drawPomodoro(layout.pomodoroBar, layout.pomodoroButton, selectedAction == Action::PomodoroOpen,
               selectedAction == Action::PomodoroPrimary);
  drawTiles(layout.tiles, selectedAction, showSelection);
  publishControls(screen, layout.bookCard, layout.pomodoroBar, layout.pomodoroButton, HandheldLayout::kButtonTouchSlop,
                  layout.tiles, layout.modeTouch);
}

void FlyleafHomeUi::drawBattery(const int x, const int y, const int percent, const bool charging) {
  // The mockup's 20x14 glyph: a 17x14 body with a nub, and up to three level bars inside.
  renderer.drawRoundedRect(x, y, 17, 14, 2, 2, true);
  renderer.fillRect(x + 17, y + 4, 2, 6);
  if (charging) {
    // Solid body with the shared 6x8 bolt knocked out in white, centred in the 13x10 inside.
    renderer.fillRect(x + 2, y + 2, 13, 10);
    BaseTheme::drawBatteryLightningBolt(renderer, x + 5, y + 3);
    return;
  }
  const int bars = std::clamp((percent + 32) / 33, 0, 3);
  for (int i = 0; i < bars; ++i) renderer.fillRect(x + 4 + i * 3, y + 4, 2, 6);
}

void FlyleafHomeUi::drawBookCard(const Box& card, const Box& cover, const bool selected) {
  const int radius = CARD_RADIUS;
  const int outline = selected ? 5 : 2;
  renderer.drawRoundedRect(card.x, card.y, card.w, card.h, outline, radius, true);
  // Text baselines inside the card, from the mockup: label, title, author, progress.
  constexpr int LABEL_BASELINE = 31;
  constexpr int TITLE_BASELINE = 56;
  constexpr int AUTHOR_BASELINE = 77;
  constexpr int PROGRESS_TOP = 95;
  constexpr int PERCENT_BASELINE = 104;
  const int coverTextX = cover.x + cover.w + 16;

  if (!drawn.book.present) {
    // A gray cover placeholder with a plus, then the same lines as a book.
    renderer.fillRectDither(cover.x, cover.y, cover.w, cover.h, Color::LightGray);
    renderer.drawRect(cover.x, cover.y, cover.w, cover.h, 2, true);
    flyleafhome::drawIcon(renderer, flyleafhome::Icon::Plus, cover.x + (cover.w - 29) / 2, cover.y + (cover.h - 29) / 2,
                          true, 60);
    const int textW = card.x + card.w - 16 - coverTextX;
    textFitted(renderer, SMALL_FONT_ID, coverTextX, card.y + LABEL_BASELINE, tr(STR_HOME_NO_BOOK_YET), textW);
    textFitted(renderer, UI_10_FONT_ID, coverTextX, card.y + TITLE_BASELINE, tr(STR_HOME_CHOOSE_BOOK), textW, BOLD);
    textFitted(renderer, SMALL_FONT_ID, coverTextX, card.y + AUTHOR_BASELINE, tr(STR_HOME_OPEN_LIBRARY_HINT), textW);
    return;
  }

  const bool withCover = coverCache.ready();
  if (withCover) {
    const bool painted = coverCache.paint(fui::Rect{static_cast<int16_t>(cover.x), static_cast<int16_t>(cover.y),
                                                    static_cast<int16_t>(cover.w), static_cast<int16_t>(cover.h)},
                                          0, coverPath);
    if (!painted) {
      // No thumbnail: the title stands in for the cover, as in the mockup.
      UITheme::drawCenteredWrappedText(renderer, Rect{cover.x + 4, cover.y + 4, cover.w - 8, cover.h - 8},
                                       SMALL_FONT_ID, title.c_str(), 4);
    }
    renderer.drawRect(cover.x, cover.y, cover.w, cover.h, 2, true);
  }

  // Text-only card (cache allocation failed): the text column starts at the card's own padding.
  const int textX = withCover ? coverTextX : card.x + 24;
  const int right = card.x + card.w - 16;
  const int textW = right - textX;
  textAt(renderer, SMALL_FONT_ID, textX, card.y + LABEL_BASELINE, tr(STR_CONTINUE_READING));
  textFitted(renderer, UI_10_FONT_ID, textX, card.y + TITLE_BASELINE, title.c_str(), textW, BOLD);
  if (!drawn.book.author.empty()) {
    textFitted(renderer, SMALL_FONT_ID, textX, card.y + AUTHOR_BASELINE, author.c_str(), textW);
  }
  if (drawn.book.progressPercent >= 0) {
    // The percent sits right of the bar; the bar leaves room for "100%" so its length never changes.
    const int barW = right - renderer.getTextWidth(SMALL_FONT_ID, "100%") - 12 - textX;
    const int barY = card.y + PROGRESS_TOP;
    renderer.drawRoundedRect(textX, barY, barW, 8, 2, 4, true);
    const int fill = (barW - 4) * drawn.book.progressPercent / 100;
    if (fill > 0) renderer.fillRect(textX + 2, barY + 2, fill, 4, true);
    char percent[8];
    snprintf(percent, sizeof(percent), "%d%%", drawn.book.progressPercent);
    textRight(renderer, SMALL_FONT_ID, right, card.y + PERCENT_BASELINE, percent);
  }
}

void FlyleafHomeUi::drawPomodoro(const Box& bar, const Box& button, const bool barSelected, const bool buttonSelected) {
  const PomodoroView& p = drawn.pomodoro;
  const bool ink = !p.inverted;  // true: black on white; false: white on black
  const int radius = CARD_RADIUS;

  if (p.inverted) {
    renderer.fillRoundedRect(bar.x, bar.y, bar.w, bar.h, radius, Color::Black);
    if (barSelected) {
      // A filled bar cannot thicken its outline: ring it just outside, like the action button.
      const Box ring = bar.grownBy(5);
      renderer.drawRoundedRect(ring.x, ring.y, ring.w, ring.h, 3, radius + 5, true);
    }
  } else {
    renderer.drawRoundedRect(bar.x, bar.y, bar.w, bar.h, barSelected ? 5 : 2, radius, true);
  }

  // The contents are laid out in the handheld bar's 74 px.
  const int top = bar.y + (bar.h - CardMetrics::kPomodoroContentHeight) / 2;
  const int textX = bar.x + 67;
  const int textRightEdge = button.x - 12;
  flyleafhome::drawIcon(renderer, flyleafhome::Icon::Pomodoro, bar.x + 18, top + 20, ink, 75);

  // A running phase says when it ends at the right of the label row ("Ends at 11:07"); with the clock
  // missing the model has no end time and nothing is drawn.
  int labelRight = textRightEdge;
  if (p.endEpoch > 0) {
    char endTime[16];
    formatEndTime(endTime, sizeof(endTime), p.endEpoch);
    if (endTime[0] != '\0') {
      char ends[40];
      snprintf(ends, sizeof(ends), tr(STR_POMODORO_ENDS_AT), endTime);
      const int room = (textRightEdge - textX) / 2;
      const char* text = renderer.getTextWidth(SMALL_FONT_ID, ends) <= room ? ends : endTime;
      textRight(renderer, SMALL_FONT_ID, textRightEdge, top + 31, text, ink);
      labelRight = textRightEdge - renderer.getTextWidth(SMALL_FONT_ID, text) - 8;
    }
  }

  char label[64];
  const char* name = tr(STR_POMODORO);
  switch (p.kind) {
    case PomodoroKind::Ready:
      snprintf(label, sizeof(label), "%s", name);
      break;
    case PomodoroKind::Working:
      snprintf(label, sizeof(label), "%s · %s", name, tr(STR_POMODORO_WORK));
      break;
    case PomodoroKind::Break:
      snprintf(label, sizeof(label), "%s · %s", name, tr(STR_POMODORO_BREAK));
      break;
    case PomodoroKind::WorkPaused:
    case PomodoroKind::BreakPaused:
      snprintf(label, sizeof(label), "%s · %s", name, tr(STR_POMODORO_PAUSED));
      break;
    case PomodoroKind::WorkEnded:
    case PomodoroKind::BreakEnded:
      snprintf(label, sizeof(label), "%s · %s", name, tr(STR_POMODORO_ENDED));
      break;
  }
  const std::string fittedLabel = renderer.truncatedText(SMALL_FONT_ID, label, labelRight - textX);
  textAt(renderer, SMALL_FONT_ID, textX, top + 31, fittedLabel.c_str(), ink);

  char headline[48];
  switch (p.kind) {
    case PomodoroKind::Ready:
      if (p.clockMissing) {
        snprintf(headline, sizeof(headline), "%s", tr(STR_POMODORO_NO_CLOCK));
      } else {
        snprintf(headline, sizeof(headline), tr(STR_HOME_POMODORO_READY), p.minutes);
      }
      break;
    case PomodoroKind::WorkEnded:
    case PomodoroKind::BreakEnded:
      snprintf(headline, sizeof(headline), "%s", tr(STR_POMODORO_ENDED));
      break;
    default:
      snprintf(headline, sizeof(headline), "%d %s", p.minutes, tr(STR_HOME_MIN_LEFT));
      break;
  }
  const std::string fittedMain = renderer.truncatedText(UI_10_FONT_ID, headline, textRightEdge - textX, BOLD);
  textAt(renderer, UI_10_FONT_ID, textX, top + 52, fittedMain.c_str(), ink, BOLD);

  if (p.progressPermille >= 0) {
    // A thin bar under the main line keeps the running bar the same height as the ready one.
    const int barW = button.x - 16 - textX;
    const int barY = top + 60;
    renderer.drawRect(textX, barY, barW, 6, 1, ink);
    const int fill = (barW - 2) * p.progressPermille / 1000;
    if (fill > 0) renderer.fillRect(textX + 1, barY + 1, fill, 4, ink);
  }

  // The button is white in both states: outlined on the white bar, plain on the black one.
  const int buttonR = BUTTON_RADIUS;
  renderer.fillRoundedRect(button.x, button.y, button.w, button.h, buttonR, Color::White);
  if (!p.inverted) renderer.drawRoundedRect(button.x, button.y, button.w, button.h, 2, buttonR, true);
  const char* command = commandLabel(p.primary);
  const flyleafhome::Icon glyph =
      p.primary == PomodoroCommand::Pause ? flyleafhome::Icon::Pause : flyleafhome::Icon::Play;
  constexpr int GLYPH_W = 14;  // the play/pause glyph at half the 48 px design size
  constexpr int GLYPH_GAP = 10;
  int font = UI_10_FONT_ID;
  EpdFontFamily::Style style = BOLD;
  int textW = renderer.getTextWidth(font, command, style);
  const bool withGlyph = GLYPH_W + GLYPH_GAP + textW <= button.w - 16;
  if (!withGlyph && textW > button.w - 12) {
    font = SMALL_FONT_ID;
    style = EpdFontFamily::REGULAR;
  }
  const std::string fitted = renderer.truncatedText(font, command, button.w - 8, style);
  textW = renderer.getTextWidth(font, fitted.c_str(), style);
  const int groupW = withGlyph ? GLYPH_W + GLYPH_GAP + textW : textW;
  int x = button.x + (button.w - groupW) / 2;
  if (withGlyph) {
    // The glyph's 48 px box at 50% is 24 px; its strokes start 6 px in.
    flyleafhome::drawIcon(renderer, glyph, x - 6, button.y + (button.h - 24) / 2, true, 50);
    x += GLYPH_W + GLYPH_GAP;
  }
  renderer.drawText(font, x, button.y + (button.h - renderer.getLineHeight(font)) / 2, fitted.c_str(), true, style);

  if (buttonSelected) {
    // A ring just outside the button, in the colour that shows against the bar.
    const Box ring = button.grownBy(5);
    renderer.drawRoundedRect(ring.x, ring.y, ring.w, ring.h, 3, buttonR + 4, ink);
  }
}

void FlyleafHomeUi::drawStatusBand(const Box& area, const StatusOffsets& o) {
  const int right = area.x + area.w;
  drawBatteryStatus(right - o.percentRightInset, area.y + o.percentBaseline, area.y + o.batteryTop);

  const int clockX = area.x + o.clockX;
  const int clockBaseline = area.y + o.clockBaseline;
  textAt(renderer, o.clockFont, clockX, clockBaseline, drawn.clock.digits);
  if (drawn.clock.suffix[0] != '\0') {
    const int after = clockX + renderer.getTextWidth(o.clockFont, drawn.clock.digits) + 10;
    textAt(renderer, UI_10_FONT_ID, after, clockBaseline, drawn.clock.suffix, true, BOLD);
  }

  if (drawn.clock.weekday >= 0 && drawn.clock.month > 0) {
    char date[64];
    snprintf(date, sizeof(date), tr(STR_HOME_DATE_FORMAT), weekdayName(drawn.clock.weekday), drawn.clock.day,
             monthName(drawn.clock.month));
    textFitted(renderer, o.dateFont, area.x + o.dateX, area.y + o.dateBaseline, date, area.w - 2 * o.dateX);
  }
}

void FlyleafHomeUi::drawTiles(const std::array<Box, HomeModel::kMaxTiles>& boxes, const Action selectedAction,
                              const bool showSelection) {
  // Icon and label sit where the mockup's 150 px tile puts them, centred in a taller tile and
  // scaled up the tile in a shorter one.
  constexpr int DESIGN_H = CardMetrics::kTileContentHeight;
  constexpr int ICON_TOP = 38;
  constexpr int LABEL_BASELINE = 105;
  constexpr int ICON_SIZE = 36;  // the 48 px design box at 75%
  constexpr int LINE_STEP = 16;
  for (int i = 0; i < drawn.tileCount; ++i) {
    const Box& t = boxes[i];
    const TileView& tile = drawn.tiles[i];
    const bool selected = showSelection && tile.enabled && selectedAction == tile.action;
    if (selected) {
      renderer.fillRoundedRect(t.x, t.y, t.w, t.h, CARD_RADIUS, Color::Black);
    } else {
      renderer.drawRoundedRect(t.x, t.y, t.w, t.h, 2, CARD_RADIUS, true);
    }
    const bool ink = !selected;
    const int designH = std::min(t.h, DESIGN_H);
    const int top = t.y + std::max(0, (t.h - DESIGN_H) / 2);
    flyleafhome::drawIcon(renderer, tileIcon(tile.tile), t.x + (t.w - ICON_SIZE) / 2,
                          top + ICON_TOP * designH / DESIGN_H, ink, 75);

    const std::string label = tileLabel(tile.tile, desk);
    std::string first = label;
    std::string second;
    splitTileLabel(renderer, label.c_str(), t.w - 12, first, second);
    const int cx = t.x + t.w / 2;
    const int baseline = top + LABEL_BASELINE * designH / DESIGN_H;
    const std::string fittedFirst = renderer.truncatedText(SMALL_FONT_ID, first.c_str(), t.w - 12);
    textCentered(renderer, SMALL_FONT_ID, cx, baseline, fittedFirst.c_str(), ink);
    if (!second.empty()) {
      const std::string fittedSecond = renderer.truncatedText(SMALL_FONT_ID, second.c_str(), t.w - 12);
      textCentered(renderer, SMALL_FONT_ID, cx, baseline + LINE_STEP, fittedSecond.c_str(), ink);
    }
    if (!tile.enabled) dimRegion(renderer, t);
  }
}

void FlyleafHomeUi::drawBatteryStatus(const int percentRight, const int percentBaseline, const int glyphTop) {
  if (!drawn.battery.known) return;
  char percent[8];
  snprintf(percent, sizeof(percent), "%d%%", drawn.battery.percent);
  textRight(renderer, SMALL_FONT_ID, percentRight, percentBaseline, percent);
  // The glyph sits 9 px left of the percent text.
  const int glyphX = percentRight - renderer.getTextWidth(SMALL_FONT_ID, percent) - 9 - 19;
  drawBattery(glyphX, glyphTop, drawn.battery.percent, drawn.battery.charging);
}

void FlyleafHomeUi::drawDesk(UiScreen& screen, const Box& area, const Action selectedAction) {
  using L = DeskLayout;
  const DeskLayout l = computeDeskLayout(area);

  // Status line: the Home icon (back to handheld mode) and the handheld battery, 13 px glyph centred on the icon.
  flyleafhome::drawIcon(renderer, flyleafhome::Icon::Home, l.homeIcon.x, l.homeIcon.y, true, 50);
  if (selectedAction == Action::ToggleMode) {
    const Box ring = l.homeIcon.grownBy(7);
    renderer.drawRoundedRect(ring.x, ring.y, ring.w, ring.h, 2, 6, true);
  }
  drawBatteryStatus(area.x + area.w - L::kMargin, area.y + L::kStatusBaseline, area.y + L::kStatusBaseline - 13);

  // Left: weekday, date and the big clock; nothing but the clock placeholder while the clock is unset.
  const int leftWidth = l.rule.x - 24 - l.left;
  if (drawn.clock.weekday >= 0 && drawn.clock.month > 0) {
    textFitted(renderer, NOTOSANS_18_FONT_ID, l.left, l.weekdayBaseline, weekdayName(drawn.clock.weekday), leftWidth,
               EpdFontFamily::ITALIC);
    char date[48];
    if (drawn.clock.year > 0) {
      snprintf(date, sizeof(date), "%d %s %d", drawn.clock.day, monthName(drawn.clock.month), drawn.clock.year);
    } else {
      snprintf(date, sizeof(date), "%d %s", drawn.clock.day, monthName(drawn.clock.month));
    }
    trackedText(renderer, SMALL_FONT_ID, l.left, l.dateBaseline, upper(date).c_str(), leftWidth);
  }
  textAt(renderer, CLOCK_50_FONT_ID, l.left, l.clockBaseline, drawn.clock.digits);
  if (drawn.clock.suffix[0] != '\0') {
    const int after = l.left + renderer.getTextWidth(CLOCK_50_FONT_ID, drawn.clock.digits) + 10;
    textAt(renderer, UI_12_FONT_ID, after, l.clockBaseline, drawn.clock.suffix, true, BOLD);
  }

  // Right: the rule, then the column. Only the column changes with the Pomodoro state.
  renderer.fillRect(l.rule.x, l.rule.y, l.rule.w, l.rule.h, true);
  drawDeskPomodoro(l.pomodoro);
  if (drawn.deskTaskCount > 0) {
    drawDeskToday(l, selectedAction);  // Today's Tasks take the reading block's place
  } else {
    drawDeskReading(l.reading);
    if (selectedAction == drawn.book.action) {
      const Box ring = l.reading.grownBy(6);
      renderer.drawRoundedRect(ring.x, ring.y, ring.w, ring.h, 2, 6, true);
    }
  }

  // The Expenses link: small text above the column; no tile (#64).
  textFitted(renderer, UI_10_FONT_ID, l.expenses.x, l.expenses.y + l.expenses.h - 12, tr(STR_HOME_EXPENSES),
             l.expenses.w);
  if (selectedAction == Action::Expenses) {
    renderer.drawRoundedRect(l.expenses.x - 4, l.expenses.y + 4, std::min(l.expenses.w, 110), l.expenses.h - 8, 2, 6,
                             true);
  }

  // The command is an outlined button the width of the column (a clear touch target); selected, it fills black.
  const bool hintSelected = selectedAction == Action::PomodoroPrimary;
  const Box hintBox = l.hint;
  if (hintSelected) {
    renderer.fillRoundedRect(hintBox.x, hintBox.y, hintBox.w, hintBox.h, 6, Color::Black);
  } else {
    renderer.drawRoundedRect(hintBox.x, hintBox.y, hintBox.w, hintBox.h, 2, 6, true);
  }
  // The command's own words, centred ("Pause timer", "Start break"); no icon (owner 2026-12-06).
  const char* command = deskCommandLabel(drawn.pomodoro.primary);
  const std::string fittedCommand = renderer.truncatedText(UI_10_FONT_ID, command, l.hint.w - 16, BOLD);
  const int commandW = renderer.getTextWidth(UI_10_FONT_ID, fittedCommand.c_str(), BOLD);
  renderer.drawText(UI_10_FONT_ID, l.hint.x + (l.hint.w - commandW) / 2,
                    l.hint.y + (l.hint.h - renderer.getLineHeight(UI_10_FONT_ID)) / 2, fittedCommand.c_str(),
                    !hintSelected, BOLD);

  // Touch: later controls win, so the hint and the Home icon sit above the blocks.
  auto& frame = screen.frame();
  const auto publish = [&frame](const Box& box, const Action action) {
    if (box.w <= 0 || box.h <= 0 || action == Action::None) return;
    frame.hit(fui::makeRect(box.x, box.y, box.w, box.h), ACTION_HOME, static_cast<int16_t>(action), fui::InputTouch);
  };
  publish(l.pomodoro, Action::PomodoroOpen);
  if (drawn.deskTaskCount > 0) {
    // The label and each title open the Today screen; each checkbox ticks its Task.
    publish(l.todayLabel, Action::Tasks);
    for (int i = 0; i < drawn.deskTaskCount; ++i) {
      publish(l.taskTitle[i], Action::Tasks);
      publish(l.taskCheck[i], drawn.deskTasks[i].tick);
    }
  } else {
    publish(l.reading, drawn.book.action);
  }
  publish(l.expenses, Action::Expenses);
  publish(hintBox, Action::PomodoroPrimary);
  publish(l.homeTouch, Action::ToggleMode);
  // The icon sits in the control center's tap band; keep its taps for the mode toggle.
  StatusBandTapExclusion::set(l.homeTouch.x, l.homeTouch.y, l.homeTouch.w, l.homeTouch.h);
}

void FlyleafHomeUi::drawDeskPomodoro(const Box& b) {
  const PomodoroView& p = drawn.pomodoro;
  // Baselines inside the block: label, the minutes, the bar, the state line (option D, owner 2026-12-06).
  constexpr int LABEL_BASELINE = 17;
  constexpr int MAIN_BASELINE = 54;
  constexpr int BAR_TOP = 70;
  constexpr int STATE_BASELINE = 92;

  textFitted(renderer, UI_10_FONT_ID, b.x, b.y + LABEL_BASELINE, tr(STR_POMODORO), b.w);

  char main[48];
  int font = NOTOSANS_16_FONT_ID;
  if (p.kind == PomodoroKind::Ready && p.clockMissing) {
    snprintf(main, sizeof(main), "%s", tr(STR_POMODORO_NO_CLOCK));
    font = UI_10_FONT_ID;
  } else {
    // Whole minutes only: the screen changes once a minute at most. Ended: the next phase's length.
    snprintf(main, sizeof(main), tr(STR_POMODORO_MINUTES_LEFT), p.minutes);
  }
  textFitted(renderer, font, b.x, b.y + MAIN_BASELINE, main, b.w);

  if (p.progressPermille >= 0) {
    // A thin track with the elapsed part drawn thick over it.
    const int barY = b.y + BAR_TOP;
    renderer.fillRect(b.x, barY + 1, b.w, 1, true);
    const int fill = b.w * p.progressPermille / 1000;
    if (fill > 0) renderer.fillRect(b.x, barY, fill, 3, true);
  }

  // The state line says what is happening: "Work until 22:14", "Paused", "Time is up, break next".
  char line[64];
  line[0] = '\0';
  switch (p.kind) {
    case PomodoroKind::Working:
    case PomodoroKind::Break:
      if (p.endEpoch > 0) {
        char endTime[16];
        formatEndTime(endTime, sizeof(endTime), p.endEpoch);
        if (endTime[0] != '\0') {
          snprintf(line, sizeof(line),
                   p.kind == PomodoroKind::Working ? tr(STR_POMODORO_WORK_UNTIL) : tr(STR_POMODORO_BREAK_UNTIL),
                   endTime);
        }
      }
      break;
    case PomodoroKind::WorkPaused:
    case PomodoroKind::BreakPaused:
      snprintf(line, sizeof(line), "%s", tr(STR_POMODORO_PAUSED_LINE));
      break;
    case PomodoroKind::WorkEnded:
      snprintf(line, sizeof(line), "%s", tr(STR_POMODORO_BREAK_NEXT));
      break;
    case PomodoroKind::BreakEnded:
      snprintf(line, sizeof(line), "%s", tr(STR_POMODORO_WORK_NEXT));
      break;
    case PomodoroKind::Ready:
      break;
  }
  if (line[0] != '\0') textFitted(renderer, SMALL_FONT_ID, b.x, b.y + STATE_BASELINE, line, b.w);
}

void FlyleafHomeUi::drawDeskToday(const DeskLayout& l, const Action selectedAction) {
  // Baselines inside the label box and a Task row (48 px): with a due line the title sits above it, without one the
  // title is centred.
  constexpr int LABEL_BASELINE = 15;
  constexpr int TITLE_BASELINE = 21;
  constexpr int DUE_BASELINE = 40;
  constexpr int TITLE_ALONE_BASELINE = 30;
  constexpr int CHECK_SIZE = 22;
  constexpr int CHECK_INSET = 4;

  textFitted(renderer, UI_10_FONT_ID, l.todayLabel.x, l.todayLabel.y + LABEL_BASELINE, tr(STR_TASKS_TODAY),
             l.todayLabel.w);
  if (selectedAction == Action::Tasks) {
    const Box ring = Box{l.todayLabel.x - 4, l.todayLabel.y, std::min(l.todayLabel.w, 90), l.todayLabel.h};
    renderer.drawRoundedRect(ring.x, ring.y, ring.w, ring.h, 2, 6, true);
  }
  for (int i = 0; i < drawn.deskTaskCount; ++i) {
    const TaskRowView& task = drawn.deskTasks[i];
    const Box& check = l.taskCheck[i];
    const Box& titleBox = l.taskTitle[i];
    const int boxY = check.y + (check.h - CHECK_SIZE) / 2;
    renderer.drawRect(check.x + CHECK_INSET, boxY, CHECK_SIZE, CHECK_SIZE, 2, true);
    if (selectedAction == task.tick) {
      const Box ring = Box{check.x + CHECK_INSET, boxY, CHECK_SIZE, CHECK_SIZE}.grownBy(5);
      renderer.drawRoundedRect(ring.x, ring.y, ring.w, ring.h, 2, 6, true);
    }
    const std::string text(task.title);
    const std::string due(task.due);
    const int baseline = due.empty() ? TITLE_ALONE_BASELINE : TITLE_BASELINE;
    textFitted(renderer, UI_10_FONT_ID, titleBox.x, titleBox.y + baseline, text.c_str(), titleBox.w, BOLD);
    if (!due.empty()) {
      // An overdue date reads bold.
      textFitted(renderer, SMALL_FONT_ID, titleBox.x, titleBox.y + DUE_BASELINE, due.c_str(), titleBox.w,
                 task.overdue ? BOLD : EpdFontFamily::REGULAR);
    }
  }
}

void FlyleafHomeUi::drawDeskReading(const Box& b) {
  // Option X (owner 2026-12-06): a regular label, the title in bold, the author and progress small.
  constexpr int LABEL_BASELINE = 15;
  constexpr int TITLE_BASELINE = 38;
  constexpr int DETAIL_BASELINE = 58;

  if (!drawn.book.present) {
    textFitted(renderer, UI_10_FONT_ID, b.x, b.y + LABEL_BASELINE, tr(STR_HOME_NO_BOOK_YET), b.w);
    textFitted(renderer, UI_10_FONT_ID, b.x, b.y + TITLE_BASELINE, tr(STR_HOME_CHOOSE_BOOK), b.w, BOLD);
    textFitted(renderer, SMALL_FONT_ID, b.x, b.y + DETAIL_BASELINE, tr(STR_HOME_OPEN_LIBRARY_HINT), b.w);
    return;
  }
  textFitted(renderer, UI_10_FONT_ID, b.x, b.y + LABEL_BASELINE, tr(STR_CONTINUE_READING), b.w);
  textFitted(renderer, UI_10_FONT_ID, b.x, b.y + TITLE_BASELINE, title.c_str(), b.w, BOLD);

  // "Author, 42%": either part alone when the other is unknown. A long author is cut, never the percent.
  const int detailBaseline = b.y + DETAIL_BASELINE;
  if (drawn.book.progressPercent < 0) {
    if (!author.empty()) textFitted(renderer, SMALL_FONT_ID, b.x, detailBaseline, author.c_str(), b.w);
    return;
  }
  char suffix[12];
  snprintf(suffix, sizeof(suffix), author.empty() ? "%d%%" : ", %d%%", drawn.book.progressPercent);
  const int suffixW = renderer.getTextWidth(SMALL_FONT_ID, suffix);
  int x = b.x;
  if (!author.empty()) {
    const std::string fitted = renderer.truncatedText(SMALL_FONT_ID, author.c_str(), std::max(0, b.w - suffixW));
    textAt(renderer, SMALL_FONT_ID, x, detailBaseline, fitted.c_str());
    x += renderer.getTextWidth(SMALL_FONT_ID, fitted.c_str());
  }
  textAt(renderer, SMALL_FONT_ID, x, detailBaseline, suffix);
}
