#include "FlyleafHomeUi.h"

#include <GfxRenderer.h>
#include <HalClock.h>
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
#include "components/UITheme.h"
#include "devicemode/DeviceModeService.h"
#include "devicemode/DeviceModeUi.h"
#include "focus/FocusService.h"
#include "fontIds.h"
#include "home/FlyleafHomeIcons.h"
#include "util/BookProgress.h"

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
    case Tile::Transfer:
      return tr(STR_HOME_TRANSFER);
    case Tile::Settings:
      return tr(STR_SETTINGS_TITLE);
    case Tile::DeskMode:
      return tr(STR_DESK_MODE);
    case Tile::HandheldMode:
      return desk ? tr(STR_HANDHELD_MODE) : tr(STR_MODE_HANDHELD);
    case Tile::Opds:
      return tr(STR_HOME_OPDS);
    case Tile::Plugins:
      return tr(STR_PLUGINS);
    case Tile::Tasks:
      return tr(STR_HOME_TASKS);
  }
  return "";
}

flyleafhome::Icon tileIcon(const Tile tile) {
  switch (tile) {
    case Tile::Library:
      return flyleafhome::Icon::Library;
    case Tile::Files:
      return flyleafhome::Icon::Files;
    case Tile::Transfer:
      return flyleafhome::Icon::Transfer;
    case Tile::Settings:
      return flyleafhome::Icon::Settings;
    case Tile::DeskMode:
      return flyleafhome::Icon::Desk;
    case Tile::HandheldMode:
      return flyleafhome::Icon::Handheld;
    case Tile::Opds:
      return flyleafhome::Icon::Globe;
    case Tile::Plugins:
      return flyleafhome::Icon::Plugins;
    case Tile::Tasks:
      return flyleafhome::Icon::Tasks;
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

// The Pomodoro widget differs between the two forms only in these two numbers.
constexpr int HANDHELD_PROGRESS_WIDTH = 220;
constexpr int HANDHELD_READY_ICON_Y = 32;
constexpr int DESK_PROGRESS_WIDTH = 172;
constexpr int DESK_READY_ICON_Y = 16;

// A redraw waits for the battery to move this many percent (the minute tick refreshes it anyway).
constexpr int BATTERY_BUCKET_PERCENT = 5;

constexpr int cardRadius(const bool desk) { return desk ? DeskLayout::kCardRadius : HandheldLayout::kCardRadius; }
constexpr int buttonRadius(const bool desk) { return desk ? DeskLayout::kButtonRadius : HandheldLayout::kButtonRadius; }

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
  if (r.getTextWidth(UI_10_FONT_ID, label, BOLD) <= maxWidth) return;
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

void FlyleafHomeUi::begin(const RecentBook* book, const bool plugins, const bool opds) {
  // Landscape is desk mode's screen (the only landscape UI); the layout and model follow the screen.
  desk = devicemodeui::isLandscape(renderer);
  hasPlugins = plugins;
  hasOpds = opds;
  hasBook = book != nullptr;
  bookIdentity = 0;
  if (book) {
    title = book->title;
    author = book->author;
    progressPercent = loadBookProgress(book->path);
    bookIdentity = fnv1a(book->path.c_str(), static_cast<uint32_t>(progressPercent + 1));
    // Allocation failure leaves ready() false and the card text-only.
    coverCache.begin();
    setCoverPath(book->coverBmpPath);
  }
  // The focus order is known before the first paint (the initial selection needs it).
  drawn = buildModel(gatherInputs());
  drawnKey = liveKey();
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

Inputs FlyleafHomeUi::gatherInputs() const {
  Inputs in;
  in.requestedMode = DEVICE_MODE.requested();
  in.book.present = hasBook;
  in.book.title = title;
  in.book.author = author;
  in.book.progressPercent = progressPercent;
  in.hasPlugins = hasPlugins;
  in.hasOpds = hasOpds;

  // The trusted clock, like the Pomodoro screen; localtime_r applies the configured timezone.
  const int64_t now = FocusService::now();
  if (now != 0) {
    const time_t epoch = static_cast<time_t>(now);
    struct tm local{};
    if (localtime_r(&epoch, &local) != nullptr) {
      in.time.known = true;
      in.time.hour = local.tm_hour;
      in.time.minute = local.tm_min;
      in.time.year = local.tm_year + 1900;
      in.time.month = local.tm_mon + 1;
      in.time.day = local.tm_mday;
      in.time.weekday = local.tm_wday;
      in.time.use12h = SETTINGS.clockFormat == 1;
    }
  }
  in.batteryPercent = static_cast<int>(powerManager.getBatteryPercentage());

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
  key.minute = now / 60;
  key.revision = FOCUS.revision();
  if (session.isRunning()) key.pomodoroMinutes = static_cast<int>((session.remainingSeconds(now) + 59) / 60);
  key.batteryBucket = static_cast<int>(powerManager.getBatteryPercentage()) / BATTERY_BUCKET_PERCENT;
  key.book = bookIdentity;
  return key;
}

bool FlyleafHomeUi::needsRedraw() const { return !(liveKey() == drawnKey); }

void FlyleafHomeUi::render(const int selected, const bool showSelection) {
  selectedIndex = selected;
  selectionVisible = showSelection;
  renderUi();
}

void FlyleafHomeUi::publishControls(UiScreen& screen, const Box& book, const Box& pomodoro, const Box& button,
                                    const int buttonSlop, const std::array<Box, HomeModel::kMaxTiles>& tiles) {
  auto& frame = screen.frame();
  // Later controls win a touch, so the button sits above the bar around it. Boxes with no area are skipped.
  const auto publish = [&frame](const Box& box, const Action action) {
    if (box.w <= 0 || box.h <= 0 || action == Action::None) return;
    frame.hit(fui::makeRect(box.x, box.y, box.w, box.h), ACTION_HOME, static_cast<int16_t>(action), fui::InputTouch);
  };
  publish(pomodoro, Action::PomodoroOpen);
  publish(book, drawn.book.action);
  for (int i = 0; i < drawn.tileCount; ++i) publish(tiles[i], drawn.tiles[i].action);  // None for the dimmed Tasks tile
  publish(button.grownBy(buttonSlop), Action::PomodoroPrimary);
}

void FlyleafHomeUi::draw(UiScreen& screen) {
  const Rect content = UITheme::getContentArea(renderer);
  const Box area{content.x, content.y, content.width, content.height};
  drawnKey = liveKey();
  drawn = buildModel(gatherInputs());
  // Offsets from the area's edges: handheld (design B) and desk (design D2).
  static constexpr StatusOffsets HANDHELD_STATUS{HandheldLayout::kMargin, 52, 150, 34, 142, 184, false};
  static constexpr StatusOffsets DESK_STATUS{40, 42, 170, 24, 126, 112, true};
  coverCache.prepare();

  const bool showSelection = selectionVisible;
  const Action selectedAction = showSelection ? drawn.focusAt(selectedIndex) : Action::None;
  if (desk) {
    const DeskLayout deskLayout = computeDeskLayout(area, drawn.tileCount);
    drawStatusBand(deskLayout.area, DESK_STATUS);
    renderer.fillRectDither(deskLayout.divider.x, deskLayout.divider.y, deskLayout.divider.w, deskLayout.divider.h,
                            Color::LightGray);
    drawBookCard(deskLayout.bookCard, deskLayout.bookCover, selectedAction == drawn.book.action);
    drawPomodoro(deskLayout.pomodoroCard, deskLayout.pomodoroButton, DESK_PROGRESS_WIDTH, DESK_READY_ICON_Y,
                 selectedAction == Action::PomodoroOpen, selectedAction == Action::PomodoroPrimary);
    drawTiles(deskLayout.tiles, selectedAction, showSelection);
    publishControls(screen, deskLayout.bookCard, deskLayout.pomodoroCard, deskLayout.pomodoroButton,
                    DeskLayout::kButtonTouchSlop, deskLayout.tiles);
    return;
  }
  const HandheldLayout layout = computeHandheldLayout(area);
  drawStatusBand(layout.area, HANDHELD_STATUS);
  renderer.fillRectDither(layout.divider.x, layout.divider.y, layout.divider.w, layout.divider.h, Color::LightGray);
  drawBookCard(layout.bookCard, layout.bookCover, selectedAction == drawn.book.action);
  drawPomodoro(layout.pomodoroBar, layout.pomodoroButton, HANDHELD_PROGRESS_WIDTH, HANDHELD_READY_ICON_Y,
               selectedAction == Action::PomodoroOpen, selectedAction == Action::PomodoroPrimary);
  drawTiles(layout.tiles, selectedAction, showSelection);
  publishControls(screen, layout.bookCard, layout.pomodoroBar, layout.pomodoroButton, HandheldLayout::kButtonTouchSlop,
                  layout.tiles);
}

void FlyleafHomeUi::drawBattery(const int x, const int y, const int percent) {
  // The mockup's 28x14 glyph at 1.5x: 42x21 body, 3px outline, nub, fill inside.
  renderer.drawRoundedRect(x, y, 42, 21, 3, 3, true);
  renderer.fillRect(x + 42, y + 6, 5, 9);
  const int fill = 32 * std::clamp(percent, 0, 100) / 100;
  if (fill > 0) renderer.fillRect(x + 5, y + 5, fill, 11);
}

void FlyleafHomeUi::drawBookCard(const Box& card, const Box& cover, const bool selected) {
  const int radius = cardRadius(desk);
  // Design B shows the book card with a heavier outline; a button selection heavier still.
  const int outline = selected ? 5 : 3;

  if (!drawn.book.present && desk) {
    // Desk: a gray cover placeholder with a plus, then the same two lines plus a hint.
    renderer.drawRoundedRect(card.x, card.y, card.w, card.h, outline, radius, true);
    renderer.fillRectDither(cover.x, cover.y, cover.w, cover.h, Color::LightGray);
    renderer.drawRect(cover.x, cover.y, cover.w, cover.h, 2, true);
    flyleafhome::drawIcon(renderer, flyleafhome::Icon::Plus, cover.x + (cover.w - 29) / 2, cover.y + 36, true, 60);
    const int textX = card.x + 98;
    const int textW = card.x + card.w - 18 - textX;
    textFitted(renderer, SMALL_FONT_ID, textX, card.y + 38, tr(STR_HOME_NO_BOOK_YET), textW);
    textFitted(renderer, UI_12_FONT_ID, textX, card.y + 72, tr(STR_HOME_CHOOSE_BOOK), textW, BOLD);
    textFitted(renderer, SMALL_FONT_ID, textX, card.y + 100, tr(STR_HOME_OPEN_LIBRARY_HINT), textW);
    return;
  }

  if (!drawn.book.present) {
    renderer.fillRoundedRect(card.x, card.y, card.w, card.h, radius, Color::LightGray);
    renderer.drawRoundedRect(card.x, card.y, card.w, card.h, outline, radius, true);
    flyleafhome::drawIcon(renderer, flyleafhome::Icon::Plus, card.x + 19, card.y + 37, true, 120);
    textAt(renderer, SMALL_FONT_ID, card.x + 98, card.y + 58, tr(STR_HOME_NO_BOOK_YET));
    textAt(renderer, UI_12_FONT_ID, card.x + 98, card.y + 92, tr(STR_HOME_CHOOSE_BOOK), true, BOLD);
    return;
  }

  renderer.drawRoundedRect(card.x, card.y, card.w, card.h, outline, radius, true);
  const bool withCover = coverCache.ready();
  if (withCover) {
    coverCache.paint(fui::Rect{static_cast<int16_t>(cover.x), static_cast<int16_t>(cover.y),
                               static_cast<int16_t>(cover.w), static_cast<int16_t>(cover.h)},
                     0, coverPath);
  }

  // Text-only card (cache allocation failed): the text column starts at the card's own padding.
  const int textX = card.x + (withCover ? 98 : 24);
  const int textW = card.x + card.w - 18 - textX;
  textAt(renderer, SMALL_FONT_ID, textX, card.y + 34, tr(STR_CONTINUE_READING));
  textFitted(renderer, UI_12_FONT_ID, textX, card.y + 66, title.c_str(), textW, BOLD);
  if (!drawn.book.author.empty()) textFitted(renderer, SMALL_FONT_ID, textX, card.y + 88, author.c_str(), textW);
  if (drawn.book.progressPercent >= 0) {
    renderer.drawRect(textX, card.y + 94, textW, 10, 2, true);
    const int fill = (textW - 4) * drawn.book.progressPercent / 100;
    if (fill > 0) renderer.fillRect(textX + 2, card.y + 96, fill, 6);
    char percent[8];
    snprintf(percent, sizeof(percent), "%d%%", drawn.book.progressPercent);
    textAt(renderer, SMALL_FONT_ID, textX, card.y + 124, percent);
  }
}

void FlyleafHomeUi::drawPomodoro(const Box& bar, const Box& button, const int progressWidth, const int readyIconY,
                                 const bool barSelected, const bool buttonSelected) {
  const PomodoroView& p = drawn.pomodoro;
  const bool ink = !p.inverted;  // true: black on white; false: white on black
  const int radius = cardRadius(desk);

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

  // A running phase makes room for the progress bar below the text.
  const int iconY = bar.y + (p.inverted ? 16 : readyIconY);
  const int labelBaseline = bar.y + (p.inverted ? 38 : 46);
  const int mainBaseline = bar.y + (p.inverted ? 78 : 80);
  const int textX = bar.x + 80;
  flyleafhome::drawIcon(renderer, flyleafhome::Icon::Pomodoro, bar.x + 16, iconY, ink);

  char label[64];
  const char* name = tr(STR_POMODORO);
  switch (p.kind) {
    case PomodoroKind::Ready:
      snprintf(label, sizeof(label), "%s", name);
      break;
    case PomodoroKind::Working:
      snprintf(label, sizeof(label), "%s - %s", name, tr(STR_POMODORO_WORK));
      break;
    case PomodoroKind::Break:
      snprintf(label, sizeof(label), "%s - %s", name, tr(STR_POMODORO_BREAK));
      break;
    case PomodoroKind::WorkPaused:
    case PomodoroKind::BreakPaused:
      snprintf(label, sizeof(label), "%s - %s", name, tr(STR_POMODORO_PAUSED));
      break;
    case PomodoroKind::WorkEnded:
    case PomodoroKind::BreakEnded:
      snprintf(label, sizeof(label), "%s - %s", name, tr(STR_POMODORO_ENDED));
      break;
  }
  const int textW = button.x - 8 - textX;
  const std::string fittedLabel = renderer.truncatedText(SMALL_FONT_ID, label, textW);
  textAt(renderer, SMALL_FONT_ID, textX, labelBaseline, fittedLabel.c_str(), ink);

  switch (p.kind) {
    case PomodoroKind::Ready: {
      char ready[48];
      if (p.clockMissing) {
        snprintf(ready, sizeof(ready), "%s", tr(STR_POMODORO_NO_CLOCK));
      } else {
        snprintf(ready, sizeof(ready), tr(STR_HOME_POMODORO_READY), p.minutes);
      }
      textFitted(renderer, UI_12_FONT_ID, textX, mainBaseline, ready, textW, BOLD);
      break;
    }
    case PomodoroKind::WorkEnded:
    case PomodoroKind::BreakEnded:
      textFitted(renderer, UI_12_FONT_ID, textX, mainBaseline, tr(STR_POMODORO_ENDED), textW, BOLD);
      break;
    default: {
      // Minutes left: the 33 px digit face, then the unit in the bold UI face.
      char minutes[8];
      snprintf(minutes, sizeof(minutes), "%d", p.minutes);
      textAt(renderer, CLOCK_16_FONT_ID, textX, mainBaseline, minutes, ink);
      const int after = textX + renderer.getTextWidth(CLOCK_16_FONT_ID, minutes) + 8;
      textAt(renderer, UI_12_FONT_ID, after, mainBaseline, tr(STR_HOME_MIN_LEFT), ink, BOLD);
      break;
    }
  }

  if (p.progressPermille >= 0) {
    const int barX = bar.x + 80;
    const int barY = bar.y + 92;
    renderer.drawRect(barX, barY, progressWidth, 8, 2, ink);
    const int fill = (progressWidth - 4) * p.progressPermille / 1000;
    if (fill > 0) renderer.fillRect(barX + 2, barY + 2, fill, 4, ink);
  }

  // A running phase also says when it ends, right of the progress bar ("Ends at 11:07"); with the clock
  // missing the model has no end time and nothing is drawn.
  if (p.endEpoch > 0) {
    char endTime[16];
    formatEndTime(endTime, sizeof(endTime), p.endEpoch);
    if (endTime[0] != '\0') {
      char ends[40];
      snprintf(ends, sizeof(ends), tr(STR_POMODORO_ENDS_AT), endTime);
      const int left = bar.x + 80 + progressWidth + 10;
      const int right = bar.x + bar.w - 16;
      // The full phrase when it fits beside the bar, else just the time.
      const char* text = renderer.getTextWidth(SMALL_FONT_ID, ends) <= right - left ? ends : endTime;
      const std::string fitted = renderer.truncatedText(SMALL_FONT_ID, text, right - left);
      textRight(renderer, SMALL_FONT_ID, right, bar.y + 102, fitted.c_str(), ink);
    }
  }

  // The action button inverts against the bar.
  renderer.fillRoundedRect(button.x, button.y, button.w, button.h, buttonRadius(desk),
                           p.inverted ? Color::White : Color::Black);
  const char* command = commandLabel(p.primary);
  int font = UI_12_FONT_ID;
  if (renderer.getTextWidth(font, command, BOLD) > button.w - 12) font = UI_10_FONT_ID;
  const std::string fitted = renderer.truncatedText(font, command, button.w - 8, BOLD);
  const int lineH = renderer.getLineHeight(font);
  renderer.drawText(font, button.x + (button.w - renderer.getTextWidth(font, fitted.c_str(), BOLD)) / 2,
                    button.y + (button.h - lineH) / 2, fitted.c_str(), p.inverted, BOLD);

  if (buttonSelected) {
    // A ring just outside the button, in the colour that shows against the bar.
    const Box ring = button.grownBy(5);
    renderer.drawRoundedRect(ring.x, ring.y, ring.w, ring.h, 3, buttonRadius(desk) + 4, ink);
  }
}

void FlyleafHomeUi::drawStatusBand(const Box& area, const StatusOffsets& o) {
  const int right = area.x + area.w;

  if (drawn.battery.known) {
    char percent[8];
    snprintf(percent, sizeof(percent), "%d%%", drawn.battery.percent);
    textRight(renderer, UI_12_FONT_ID, right - o.percentRightInset, area.y + o.percentBaseline, percent, true, BOLD);
    drawBattery(right - o.batteryRightInset, area.y + o.batteryTop, drawn.battery.percent);
  }

  const int clockX = area.x + 14;
  const int clockBaseline = area.y + o.clockBaseline;
  textAt(renderer, CLOCK_50_FONT_ID, clockX, clockBaseline, drawn.clock.digits);
  if (drawn.clock.suffix[0] != '\0') {
    const int after = clockX + renderer.getTextWidth(CLOCK_50_FONT_ID, drawn.clock.digits) + 10;
    textAt(renderer, UI_12_FONT_ID, after, clockBaseline, drawn.clock.suffix, true, BOLD);
  }

  if (drawn.clock.weekday >= 0 && drawn.clock.month > 0) {
    char date[64];
    snprintf(date, sizeof(date), tr(STR_HOME_DATE_FORMAT), weekdayName(drawn.clock.weekday), drawn.clock.day,
             monthName(drawn.clock.month));
    if (o.dateAtRight) {
      textRight(renderer, UI_12_FONT_ID, right - DeskLayout::kMargin, area.y + o.dateBaseline, date);
    } else {
      textFitted(renderer, UI_12_FONT_ID, area.x + 22, area.y + o.dateBaseline, date, area.w - 44);
    }
  }
}

void FlyleafHomeUi::drawTiles(const std::array<Box, HomeModel::kMaxTiles>& boxes, const Action selectedAction,
                              const bool showSelection) {
  // Desk tiles are taller: the label sits 18 px above the bottom edge, a second line 24 px above that.
  const int bottomGap = desk ? 18 : 16;
  constexpr int LINE_STEP = 24;
  for (int i = 0; i < drawn.tileCount; ++i) {
    const Box& t = boxes[i];
    const TileView& tile = drawn.tiles[i];
    const bool selected = showSelection && tile.enabled && selectedAction == tile.action;
    renderer.drawRoundedRect(t.x, t.y, t.w, t.h, selected ? 5 : 2, cardRadius(desk), true);
    flyleafhome::drawIcon(renderer, tileIcon(tile.tile), t.x + (t.w - 48) / 2, t.y + 14);

    const std::string label = tileLabel(tile.tile, desk);
    std::string first = label;
    std::string second;
    if (tile.tile == Tile::Tasks) {
      second = tr(STR_HOME_TASKS_SOON);
    } else if (desk) {
      splitTileLabel(renderer, label.c_str(), t.w - 12, first, second);
    }
    const int cx = t.x + t.w / 2;
    const int lastBaseline = t.y + t.h - bottomGap;
    if (second.empty()) {
      const std::string fitted = renderer.truncatedText(UI_10_FONT_ID, first.c_str(), t.w - 12, BOLD);
      textCentered(renderer, UI_10_FONT_ID, cx, lastBaseline, fitted.c_str(), true, BOLD);
    } else {
      const std::string fittedFirst = renderer.truncatedText(UI_10_FONT_ID, first.c_str(), t.w - 12, BOLD);
      const std::string fittedSecond = renderer.truncatedText(UI_10_FONT_ID, second.c_str(), t.w - 12, BOLD);
      textCentered(renderer, UI_10_FONT_ID, cx, lastBaseline - LINE_STEP, fittedFirst.c_str(), true, BOLD);
      textCentered(renderer, UI_10_FONT_ID, cx, lastBaseline, fittedSecond.c_str(), true, BOLD);
    }
    if (!tile.enabled) dimRegion(renderer, t);
  }
}
