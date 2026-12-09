#pragma once
#include <atomic>
#include <functional>
#include <vector>

#include "./FileBrowserActivity.h"
#include "RecentBooksStore.h"
#include "activities/Activity.h"
#include "components/CoverGridHomeUi.h"
#include "home/FlyleafHomeUi.h"
#include "util/ButtonNavigator.h"

struct Rect;

class HomeActivity final : public Activity {
  std::unique_ptr<CoverGridHomeUi> coverGridUi;
  // Flyleaf Home: the handheld launcher in portrait (Flyleaf theme) and the desk Home in landscape (any
  // theme). Null on the other themes' portrait Home, and if allocation fails.
  std::unique_ptr<FlyleafHomeUi> flyleafUi;
  bool flyleafSelectionVisible = false;  // the ring shows only after a button press
  bool flyleafRedrawRequested = false;
  // A desk checkbox tap could not save: latched by the loop task, cleared only by the render that shows it.
  std::atomic<bool> deskTickFailed{false};
  unsigned long flyleafLastCheckMs = 0;
  ButtonNavigator buttonNavigator;
  int selectorIndex = 0;
  int menuFirstRow = 0;     // first visible row of the legacy-theme menu when it is taller than the screen
  int menuVisibleRows = 0;  // rows the legacy-theme menu fits on screen, set by render()
  // The menu window on the panel: taps hit-test against it, not a window render() has moved but not yet shown.
  int displayedMenuFirstRow = 0;
  int displayedMenuRows = 0;
  bool recentsLoading = false;
  bool recentsLoaded = false;
  bool firstRenderDone = false;
  bool hasOpdsServers = false;
  bool hasPlugins = false;
  // The home "library" slot (index 2) shows Plugins when any plugin is
  // installed, otherwise OPDS. The index converters gate on its presence.
  bool hasLibrarySlot() const { return hasPlugins || hasOpdsServers; }
  bool hasContinueReading = false;
  bool coverRendered = false;      // Track if cover has been rendered once
  bool coverBufferStored = false;  // Track if cover buffer is stored
  uint8_t* coverBuffer = nullptr;  // HomeActivity's own buffer for cover image
  size_t coverBufferSize = 0;      // Bytes allocated to coverBuffer
  // Logical rect last passed to drawRecentBookCover. The cover snapshot only
  // needs to cover this region, not the entire framebuffer, so we cache the
  // tile instead of all 48 KB. Set in render() before the call.
  int coverRectX = 0;
  int coverRectY = 0;
  int coverRectW = 0;
  int coverRectH = 0;
  std::vector<RecentBook> recentBooks;
  const HomeMenuItem initialMenuItem;
  const bool cleanInitialRefresh;

  // Convert HomeMenuItem to menu index (used in onEnter)
  static int menuItemToIndex(HomeMenuItem item, bool hasOpdsUrl) {
    int i = 0;
    if (item == HomeMenuItem::FILE_BROWSER) return i;
    ++i;
    if (item == HomeMenuItem::LIBRARY) return i;
    ++i;
    if (item == HomeMenuItem::OPDS_BROWSER) return hasOpdsUrl ? i : 0;
    if (hasOpdsUrl) ++i;
    if (item == HomeMenuItem::FILE_TRANSFER) return i;
    ++i;
    if (item == HomeMenuItem::POMODORO) return i;
    ++i;
    if (item == HomeMenuItem::EXPENSES) return i;
    ++i;
    if (item == HomeMenuItem::SETTINGS_MENU) return i;
    ++i;
    if (item == HomeMenuItem::MODE_TOGGLE) return i;
    return 0;
  }

  // Convert menu index to HomeMenuItem (used in loop)
  static HomeMenuItem indexToMenuItem(int idx, bool hasOpdsUrl) {
    int i = 0;
    if (idx == i++) return HomeMenuItem::FILE_BROWSER;
    if (idx == i++) return HomeMenuItem::LIBRARY;
    if (hasOpdsUrl && idx == i++) return HomeMenuItem::OPDS_BROWSER;
    if (idx == i++) return HomeMenuItem::FILE_TRANSFER;
    if (idx == i++) return HomeMenuItem::POMODORO;
    if (idx == i++) return HomeMenuItem::EXPENSES;
    if (idx == i++) return HomeMenuItem::SETTINGS_MENU;
    if (idx == i) return HomeMenuItem::MODE_TOGGLE;
    return HomeMenuItem::NONE;
  }
  void loopFlyleaf();
  void renderFlyleaf();
  void moveFlyleafSelection(int direction);
  void performFlyleafAction(homemodel::Action action);
  void runPomodoroCommand();
  void onRecentBookSelected(const std::string& path);
  void onFileBrowserOpen();
  void onLibraryOpen();
  void onSettingsOpen();
  void onFileTransferOpen();
  void onPomodoroOpen();
  void onTasksOpen();
  void onExpensesOpen();
  void onModeToggle();
  void onOpdsBrowserOpen();
  void onPluginsOpen();

  int getMenuItemCount() const;
  bool storeCoverBuffer();    // Store frame buffer for cover image
  bool restoreCoverBuffer();  // Restore frame buffer from stored cover
  void freeCoverBuffer();     // Free the stored cover buffer
  void loadRecentBooks(int maxBooks);
  void loadRecentCovers(int coverHeight);
  void fillCoverGridFromLibrary();
  void resolveGridCoverPaths();
  void loadGridCover(RecentBook& book, int height, bool& showingLoading, Rect& popupRect);

 public:
  explicit HomeActivity(GfxRenderer& renderer, MappedInputManager& mappedInput,
                        HomeMenuItem initialMenuItemValue = HomeMenuItem::NONE, bool cleanInitialRefresh = false)
      : Activity("Home", renderer, mappedInput),
        initialMenuItem(initialMenuItemValue),
        cleanInitialRefresh(cleanInitialRefresh) {}
  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&&) override;
  bool isHomeActivity() const override { return true; }
  bool allowsLongIdleSleep() const override { return true; }
  void closeTouchRouting() override {
    if (coverGridUi) coverGridUi->closeRouting();
    if (flyleafUi) flyleafUi->closeRouting();
  }
};
