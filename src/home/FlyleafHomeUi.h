#pragma once

#include <array>
#include <cstdint>
#include <string>

#include "components/HomeCoverCache.h"
#include "components/UiAppHost.h"
#include "home/DeskTasks.h"
#include "home/HomeLayout.h"
#include "home/HomeModel.h"

class GfxRenderer;
class MappedInputManager;
struct RecentBook;

// Draws the Flyleaf Home from a HomeModel: the handheld launcher (design B) on a portrait screen, the desk
// Home (design M2, issue #52) on a landscape one (desk mode), both from the same pure model. Each render publishes
// its touch targets as controls carrying their homemodel::Action; UiAppHost owns the interaction table and the uiReady
// handshake. Owns no navigation: HomeActivity maps the returned Actions. Gathers the live Inputs (clock, battery, focus
// session, device mode) itself so the pure model stays I/O-free.
class FlyleafHomeUi final : public UiAppHost {
 public:
  static constexpr int COVER_WIDTH = homemodel::CardMetrics::kCoverWidth;
  static constexpr int COVER_HEIGHT = homemodel::CardMetrics::kCoverHeight;
  // Thumbs are generated at the drawn size plus a little bleed, like the cover grid's.
  static constexpr int THUMB_HEIGHT = COVER_HEIGHT + 8;

  explicit FlyleafHomeUi(GfxRenderer& renderer);

  // Screen entry. book is the current book (front of the recents) or null. Loads its saved
  // progress once and allocates the PSRAM cover cache; if that fails the card is text-only. The desk Home also
  // reads the Tasks file here (once) for its Today block.
  void begin(const RecentBook* book);
  // The book's cover path template (with [HEIGHT]); resolves it to THUMB_HEIGHT and drops any snapshot.
  void setCoverPath(const std::string& coverBmpPath);
  // The desk Home draws no cover, so it never asks for a thumbnail.
  bool coverAvailable() const { return !desk && coverCache.ready(); }

  // Draws the whole screen into the framebuffer (the caller clears first and displays after) and publishes its
  // controls. selected is an index into the model's focus order; the ring shows only when showSelection.
  void render(int selected, bool showSelection);

  // True when the live state would draw differently from the last render: the minute, the Pomodoro
  // session (revision or minutes left), the battery bucket or the current book changed. Compares a few
  // integers: no drawing, no I/O, no model rebuild.
  bool needsRedraw() const;
  // Desk Home: reads the Tasks file again when the local Day changed since the last read (midnight, or the clock
  // was set), so Today's block follows the Day. The caller redraws. A comparison of two integers otherwise.
  void reloadTasksIfDayChanged();
  // Desk Home: ticks the Task in the given slot (one write); the caller redraws.
  DeskTasks::TickResult tickTask(int slot) { return deskTasks.tick(slot); }
  // Desk Home: the message the last tick left for a popup (see DeskTasks::takeNotice), or empty.
  std::string takeDeskNotice() { return deskTasks.takeNotice(); }

  // The control tapped this pass (on touch release), or Action::None. Routes through the published table.
  homemodel::Action tappedAction(const MappedInputManager& input);
  int focusCount() const { return drawn.focusCount; }
  homemodel::Action focusAt(int index) const { return drawn.focusAt(index); }
  int focusIndexOf(homemodel::Action action) const { return drawn.focusIndexOf(action); }

 private:
  static void screenFn(UiScreen& screen, void* user);
  static void onAction(const freeink::ui::ActionEvent& event, void* user);
  void draw(UiScreen& screen);
  void publishControls(UiScreen& screen, const homemodel::Box& book, const homemodel::Box& pomodoro,
                       const homemodel::Box& button, int buttonSlop,
                       const std::array<homemodel::Box, homemodel::HomeModel::kMaxTiles>& tiles,
                       const homemodel::Box& modeTouch);
  // charging comes from the LiveKey sampled for the same draw, so the bolt and the redraw check never disagree.
  homemodel::Inputs gatherInputs(bool charging) const;
  homemodel::HomeModel buildModel(const homemodel::Inputs& in) const;

  // Where the handheld status band's pieces sit.
  struct StatusOffsets {
    int clockFont;
    int clockX;
    int clockBaseline;
    int dateFont;
    int dateX;  // left edge; also the right margin of the fitted date
    int dateBaseline;
    int percentRightInset;  // battery percent text, right edge, from the area's right edge
    int percentBaseline;
    int batteryTop;  // the glyph sits left of the percent text
  };
  void drawStatusBand(const homemodel::Box& area, const StatusOffsets& offsets);
  // The battery glyph (with the charging bolt) and the percent, right-aligned at percentRight: one look on both forms.
  void drawBatteryStatus(int percentRight, int percentBaseline, int glyphTop);
  // The M2 desk Home: draws it and publishes its controls.
  void drawDesk(UiScreen& screen, const homemodel::Box& area, homemodel::Action selectedAction);
  void drawDeskPomodoro(const homemodel::Box& block);
  void drawDeskReading(const homemodel::Box& block);
  void drawDeskToday(const homemodel::DeskLayout& layout, homemodel::Action selectedAction);

  // What decides a redraw, from live state only.
  struct LiveKey {
    int64_t minute = 0;        // the shown local minute (year, day, hour, minute); 0 while no clock is known
    uint32_t revision = 0;     // FocusService revision: every session change
    int pomodoroMinutes = -1;  // minutes left of a running phase (ticks off the wall-clock minute), else -1
    int batteryBucket = -1;
    bool charging = false;  // plugging in or out redraws the bolt
    uint32_t book = 0;
    bool operator==(const LiveKey& o) const {
      return minute == o.minute && revision == o.revision && pomodoroMinutes == o.pomodoroMinutes &&
             batteryBucket == o.batteryBucket && charging == o.charging && book == o.book;
    }
  };
  LiveKey liveKey() const;
  void drawBookCard(const homemodel::Box& card, const homemodel::Box& cover, bool selected);
  void drawPomodoro(const homemodel::Box& bar, const homemodel::Box& button, bool barSelected, bool buttonSelected);
  void drawTiles(const std::array<homemodel::Box, homemodel::HomeModel::kMaxTiles>& boxes,
                 homemodel::Action selectedAction, bool showSelection);
  void drawBattery(int x, int y, int percent, bool charging);

  GfxRenderer& renderer;
  HomeCoverCache coverCache;
  bool hasBook = false;
  std::string title;
  std::string author;
  std::string coverPath;  // resolved to THUMB_HEIGHT, empty when there is no cover
  int progressPercent = -1;
  DeskTasks deskTasks;  // loaded on the desk Home only

  homemodel::HomeModel drawn;  // the model of the last paint (the focus order); rebuilt by each paint
  bool desk = false;           // landscape screen: the desk form of the model and layout
  int selectedIndex = 0;       // render() arguments, read by the paint on the render task
  bool selectionVisible = false;
  homemodel::Action pending = homemodel::Action::None;
  uint32_t bookIdentity = 0;  // hash of the current book's path and progress, set by begin()
  LiveKey drawnKey;
};
