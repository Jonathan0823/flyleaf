#include "FlyleafHomeUi.h"

#include <GfxRenderer.h>
#include <HalPowerManager.h>
#include <I18n.h>

#include <algorithm>
#include <cstdio>
#include <ctime>

#include "CrossPointSettings.h"
#include "RecentBooksStore.h"
#include "components/UITheme.h"
#include "devicemode/DeviceModeService.h"
#include "fontIds.h"
#include "focus/FocusService.h"
#include "home/FlyleafHomeIcons.h"
#include "util/BookProgress.h"

namespace fui = freeink::ui;
using namespace homemodel;

namespace {

constexpr auto BOLD = EpdFontFamily::BOLD;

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

void textFitted(const GfxRenderer& r, const int font, const int x, const int baseline, const std::string& text,
                const int maxWidth, const EpdFontFamily::Style style = EpdFontFamily::REGULAR) {
  const std::string fitted = r.truncatedText(font, text.c_str(), maxWidth, style);
  textAt(r, font, x, baseline, fitted.c_str(), true, style);
}

const char* weekdayName(const int weekday) {
  static constexpr StrId NAMES[7] = {StrId::STR_WEEKDAY_SUNDAY,    StrId::STR_WEEKDAY_MONDAY,
                                     StrId::STR_WEEKDAY_TUESDAY,   StrId::STR_WEEKDAY_WEDNESDAY,
                                     StrId::STR_WEEKDAY_THURSDAY,  StrId::STR_WEEKDAY_FRIDAY,
                                     StrId::STR_WEEKDAY_SATURDAY};
  return I18N.get(NAMES[std::clamp(weekday, 0, 6)]);
}

const char* monthName(const int month) {
  static constexpr StrId NAMES[12] = {StrId::STR_MONTH_JANUARY,  StrId::STR_MONTH_FEBRUARY, StrId::STR_MONTH_MARCH,
                                      StrId::STR_MONTH_APRIL,    StrId::STR_MONTH_MAY,      StrId::STR_MONTH_JUNE,
                                      StrId::STR_MONTH_JULY,     StrId::STR_MONTH_AUGUST,   StrId::STR_MONTH_SEPTEMBER,
                                      StrId::STR_MONTH_OCTOBER,  StrId::STR_MONTH_NOVEMBER, StrId::STR_MONTH_DECEMBER};
  return I18N.get(NAMES[std::clamp(month, 1, 12) - 1]);
}

const char* tileLabel(const Tile tile) {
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
      return tr(STR_MODE_HANDHELD);
    case Tile::Opds:
      return tr(STR_HOME_OPDS);
    case Tile::Plugins:
      return tr(STR_PLUGINS);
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
    case Tile::HandheldMode:
      return flyleafhome::Icon::Desk;
    case Tile::Opds:
      return flyleafhome::Icon::Globe;
    case Tile::Plugins:
      return flyleafhome::Icon::Plugins;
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

}  // namespace

FlyleafHomeUi::FlyleafHomeUi(GfxRenderer& renderer) : renderer(renderer), coverCache(renderer) {}

void FlyleafHomeUi::begin(const RecentBook* book, const bool plugins, const bool opds) {
  hasPlugins = plugins;
  hasOpds = opds;
  hasBook = book != nullptr;
  if (book) {
    title = book->title;
    author = book->author;
    progressPercent = loadBookProgress(book->path);
    // Allocation failure leaves ready() false and the card text-only.
    coverCache.begin();
    setCoverPath(book->coverBmpPath);
  }
  // The focus order is known before the first paint (the initial selection needs it).
  drawn = build(gatherInputs());
}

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
    struct tm local {};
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
  in.focus.clockSet = now != 0;
  return in;
}

bool FlyleafHomeUi::needsRedraw() const { return !hasDrawn || build(gatherInputs()).contentKey() != drawnKey; }

Action FlyleafHomeUi::actionAt(const int x, const int y) const {
  return hasDrawn ? hitTest(drawn, layout, x, y) : Action::None;
}

void FlyleafHomeUi::render(const int selected, const bool showSelection) {
  const Rect content = UITheme::getContentArea(renderer);
  layout = computeHandheldLayout(Box{content.x, content.y, content.width, content.height});
  drawn = build(gatherInputs());
  drawnKey = drawn.contentKey();
  hasDrawn = true;
  coverCache.prepare();

  const Action selectedAction = showSelection ? drawn.focusAt(selected) : Action::None;
  drawStatus();
  renderer.fillRectDither(layout.divider.x, layout.divider.y, layout.divider.w, layout.divider.h, Color::LightGray);
  drawBookCard(selectedAction == drawn.book.action);
  drawPomodoro(selectedAction == Action::PomodoroPrimary);
  drawTiles(selectedAction, showSelection);
}

void FlyleafHomeUi::drawBattery(const int x, const int y, const int percent) {
  // The mockup's 28x14 glyph at 1.5x: 42x21 body, 3px outline, nub, fill inside.
  renderer.drawRoundedRect(x, y, 42, 21, 3, 3, true);
  renderer.fillRect(x + 42, y + 6, 5, 9);
  const int fill = 32 * std::clamp(percent, 0, 100) / 100;
  if (fill > 0) renderer.fillRect(x + 5, y + 5, fill, 11);
}

void FlyleafHomeUi::drawStatus() {
  const Box& area = layout.area;
  const int right = area.x + area.w - HandheldLayout::kMargin;

  if (drawn.battery.known) {
    char percent[8];
    snprintf(percent, sizeof(percent), "%d%%", drawn.battery.percent);
    textRight(renderer, UI_12_FONT_ID, right, area.y + 52, percent, true, BOLD);
    drawBattery(area.x + area.w - 150, area.y + 34, drawn.battery.percent);
  }

  const int clockX = area.x + 14;
  const int clockBaseline = area.y + 142;
  textAt(renderer, CLOCK_50_FONT_ID, clockX, clockBaseline, drawn.clock.digits);
  if (drawn.clock.suffix[0] != '\0') {
    const int after = clockX + renderer.getTextWidth(CLOCK_50_FONT_ID, drawn.clock.digits) + 10;
    textAt(renderer, UI_12_FONT_ID, after, clockBaseline, drawn.clock.suffix, true, BOLD);
  }

  if (drawn.clock.weekday >= 0 && drawn.clock.month > 0) {
    char date[64];
    snprintf(date, sizeof(date), tr(STR_HOME_DATE_FORMAT), weekdayName(drawn.clock.weekday), drawn.clock.day,
             monthName(drawn.clock.month));
    textFitted(renderer, UI_12_FONT_ID, area.x + 22, area.y + 184, date, area.w - 44);
  }
}

void FlyleafHomeUi::drawBookCard(const bool selected) {
  const Box& card = layout.bookCard;
  const int radius = HandheldLayout::kCardRadius;
  // Design B shows the book card with a heavier outline; a button selection heavier still.
  const int outline = selected ? 5 : 3;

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
    const Box& c = layout.bookCover;
    coverCache.paint(fui::Rect{static_cast<int16_t>(c.x), static_cast<int16_t>(c.y), static_cast<int16_t>(c.w),
                               static_cast<int16_t>(c.h)},
                     0, coverPath);
  }

  // Text-only card (cache allocation failed): the text column starts at the card's own padding.
  const int textX = card.x + (withCover ? 98 : 24);
  const int textW = card.x + card.w - 18 - textX;
  textAt(renderer, SMALL_FONT_ID, textX, card.y + 34, tr(STR_CONTINUE_READING));
  textFitted(renderer, UI_12_FONT_ID, textX, card.y + 66, drawn.book.title, textW, BOLD);
  if (!drawn.book.author.empty()) textFitted(renderer, SMALL_FONT_ID, textX, card.y + 88, drawn.book.author, textW);
  if (drawn.book.progressPercent >= 0) {
    renderer.drawRect(textX, card.y + 94, textW, 10, 2, true);
    const int fill = (textW - 4) * drawn.book.progressPercent / 100;
    if (fill > 0) renderer.fillRect(textX + 2, card.y + 96, fill, 6);
    char percent[8];
    snprintf(percent, sizeof(percent), "%d%%", drawn.book.progressPercent);
    textAt(renderer, SMALL_FONT_ID, textX, card.y + 124, percent);
  }
}

void FlyleafHomeUi::drawPomodoro(const bool buttonSelected) {
  const Box& bar = layout.pomodoroBar;
  const Box& button = layout.pomodoroButton;
  const PomodoroView& p = drawn.pomodoro;
  const bool ink = !p.inverted;  // true: black on white; false: white on black
  const int radius = HandheldLayout::kCardRadius;

  if (p.inverted) {
    renderer.fillRoundedRect(bar.x, bar.y, bar.w, bar.h, radius, Color::Black);
  } else {
    renderer.drawRoundedRect(bar.x, bar.y, bar.w, bar.h, 2, radius, true);
  }

  // A running phase makes room for the progress bar below the text.
  const int iconY = bar.y + (p.inverted ? 16 : 32);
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
  const int textW = button.x - 16 - textX;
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
    constexpr int BAR_W = 220;
    renderer.drawRect(barX, barY, BAR_W, 8, 2, ink);
    const int fill = (BAR_W - 4) * p.progressPermille / 1000;
    if (fill > 0) renderer.fillRect(barX + 2, barY + 2, fill, 4, ink);
  }

  // The action button inverts against the bar.
  renderer.fillRoundedRect(button.x, button.y, button.w, button.h, HandheldLayout::kButtonRadius,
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
    renderer.drawRoundedRect(ring.x, ring.y, ring.w, ring.h, 3, HandheldLayout::kButtonRadius + 4, ink);
  }
}

void FlyleafHomeUi::drawTiles(const Action selectedAction, const bool showSelection) {
  for (int i = 0; i < drawn.tileCount; ++i) {
    const Box& t = layout.tiles[i];
    const bool selected = showSelection && selectedAction == drawn.tiles[i].action;
    renderer.drawRoundedRect(t.x, t.y, t.w, t.h, selected ? 5 : 2, HandheldLayout::kCardRadius, true);
    flyleafhome::drawIcon(renderer, tileIcon(drawn.tiles[i].tile), t.x + (t.w - 48) / 2, t.y + 14);
    const char* label = tileLabel(drawn.tiles[i].tile);
    const std::string fitted = renderer.truncatedText(UI_10_FONT_ID, label, t.w - 12, BOLD);
    textCentered(renderer, UI_10_FONT_ID, t.x + t.w / 2, t.y + t.h - 16, fitted.c_str(), true, BOLD);
  }
}
