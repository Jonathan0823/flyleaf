#pragma once

#include <array>
#include <cstdint>
#include <string>

#include "components/HomeCoverCache.h"
#include "home/HomeLayout.h"
#include "home/HomeModel.h"

class GfxRenderer;
struct RecentBook;

// Draws the Flyleaf Home from a HomeModel and answers touch hit-tests against the layout it drew:
// the handheld launcher (design B) on a portrait screen, the desk Home (design D2) on a landscape
// one (desk mode), both from the same pure model and with the same drawing helpers. Owns no navigation: HomeActivity
// maps the returned Actions. Gathers the live Inputs (clock, battery, focus session, device mode) itself so the pure
// model stays I/O-free.
class FlyleafHomeUi {
 public:
  static constexpr int COVER_WIDTH = 66;
  static constexpr int COVER_HEIGHT = 104;
  // Thumbs are generated at the drawn size plus a little bleed, like the cover grid's.
  static constexpr int THUMB_HEIGHT = COVER_HEIGHT + 8;

  explicit FlyleafHomeUi(GfxRenderer& renderer);

  // Screen entry. book is the current book (front of the recents) or null. Loads its saved
  // progress once and allocates the PSRAM cover cache; if that fails the card is text-only.
  void begin(const RecentBook* book, bool hasPlugins, bool hasOpds);
  // The book's cover path template (with [HEIGHT]); resolves it to THUMB_HEIGHT and drops any snapshot.
  void setCoverPath(const std::string& coverBmpPath);
  bool coverAvailable() const { return coverCache.ready(); }

  // Draws the whole screen into the framebuffer (the caller clears first and displays after).
  // selected is an index into the model's focus order; the ring shows only when showSelection.
  void render(int selected, bool showSelection);

  // True when the live state would draw differently from the last render: the minute changed or
  // the Pomodoro state did. Cheap: no drawing, no I/O.
  bool needsRedraw() const;

  homemodel::Action actionAt(int x, int y) const;
  int focusCount() const { return drawn.focusCount; }
  homemodel::Action focusAt(int index) const { return drawn.focusAt(index); }
  int focusIndexOf(homemodel::Action action) const { return drawn.focusIndexOf(action); }

 private:
  homemodel::Inputs gatherInputs() const;
  homemodel::HomeModel buildModel(const homemodel::Inputs& in) const;
  void drawStatus();
  void drawDeskStatus();
  void drawBookCard(const homemodel::Box& card, const homemodel::Box& cover, bool selected);
  void drawPomodoro(const homemodel::Box& bar, const homemodel::Box& button, int progressWidth, int readyIconY,
                    bool buttonSelected);
  void drawTiles(const std::array<homemodel::Box, homemodel::HomeModel::kMaxTiles>& boxes,
                 homemodel::Action selectedAction, bool showSelection);
  void drawBattery(int x, int y, int percent);

  GfxRenderer& renderer;
  HomeCoverCache coverCache;
  bool hasBook = false;
  std::string title;
  std::string author;
  std::string coverPath;  // resolved to THUMB_HEIGHT, empty when there is no cover
  int progressPercent = -1;
  bool hasPlugins = false;
  bool hasOpds = false;

  homemodel::HomeModel drawn;
  bool desk = false;  // landscape screen: the desk form of the model and layout
  homemodel::HandheldLayout layout;
  homemodel::DeskLayout deskLayout;
  uint32_t drawnKey = 0;
  bool hasDrawn = false;
};
