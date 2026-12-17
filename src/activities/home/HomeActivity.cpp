#include "HomeActivity.h"

#include <Bitmap.h>
#include <Epub.h>
#include <FsHelpers.h>
#include <GfxRenderer.h>
#include <HalDisplay.h>
#include <HalStorage.h>
#include <I18n.h>
#include <LibraryBuilder.h>
#include <LibraryIndexFile.h>
#include <Memory.h>
#include <Txt.h>
#include <Utf8.h>
#include <Xtc.h>

#include <algorithm>
#include <cstring>
#include <vector>

#include "CrossPointSettings.h"
#include "CrossPointState.h"
#include "HapticFeedback.h"
#include "MappedInputManager.h"
#include "OpdsServerStore.h"
#include "RecentBooksStore.h"
#include "components/UITheme.h"
#include "devicemode/DeviceModeService.h"
#include "devicemode/DeviceModeUi.h"
#include "focus/FocusService.h"
#include "fontIds.h"
#include "home/CoverFailureList.h"
#include "home/CoverGridRedraw.h"
#include "reading/ClockHint.h"

namespace {
homemodel::Action flyleafActionFor(const HomeMenuItem item) {
  using homemodel::Action;
  switch (item) {
    case HomeMenuItem::FILE_BROWSER:
      return Action::Files;
    case HomeMenuItem::LIBRARY:
      return Action::Library;
    case HomeMenuItem::OPDS_BROWSER:  // Plugins and OPDS open from the Library screen
      return Action::Library;
    case HomeMenuItem::FILE_TRANSFER:
      return Action::Connect;
    case HomeMenuItem::POMODORO:  // coming back from the Pomodoro screen: the bar body that opens it
      return Action::PomodoroOpen;
    case HomeMenuItem::EXPENSES:
      return Action::Expenses;
    case HomeMenuItem::SETTINGS_MENU:
      return Action::Settings;
    case HomeMenuItem::MODE_TOGGLE:
      return Action::ToggleMode;
    case HomeMenuItem::NONE:
      break;
  }
  return Action::None;
}
}  // namespace

int HomeActivity::getMenuItemCount() const {
  int count = 7;  // File Browser, Library, File transfer, Pomodoro, Expenses, Settings, Desk/Handheld mode
  if (!recentBooks.empty()) {
    count += recentBooks.size();
  }
  if (hasLibrarySlot()) {
    count++;
  }
  return count;
}

void HomeActivity::loadRecentBooks(int maxBooks) {
  recentBooks.clear();
  const auto& books = RECENT_BOOKS.getBooks();
  recentBooks.reserve(coverGridUi ? maxBooks : std::min(static_cast<int>(books.size()), maxBooks));

  for (const RecentBook& book : books) {
    // Limit to maximum number of recent books
    if (recentBooks.size() >= maxBooks) {
      break;
    }

    // Skip if file no longer exists
    if (RecentBooksStore::isMissing(book)) {
      continue;
    }

    recentBooks.push_back(book);
  }
}

void HomeActivity::fillCoverGridFromLibrary() {
  if (recentBooks.size() >= CoverGridHomeUi::MAX_BOOKS) return;
  // Keep the index and record together off the task stack; reuse for every row.
  struct LibraryReader {
    library::LibraryIndexFile index;
    library::ClixRecord record;
  };
  auto reader = makeUniqueNoThrow<LibraryReader>();
  if (!reader) {
    LOG_ERR("HOME", "OOM: library index");
    return;
  }
  auto& index = reader->index;
  auto& record = reader->record;
  if (!index.open(library::libraryIndexPath())) {
    index.close();
    GUI.drawPopup(renderer, tr(STR_LIBRARY_REBUILDING));
    library::BuildStats stats;
    if (!library::buildLibraryIndex("/", stats, SETTINGS.libraryUseMetadata != 0) ||
        !index.open(library::libraryIndexPath())) {
      LOG_ERR("HOME", "Cannot populate cover grid from library");
      return;
    }
  }
  for (uint16_t row = 0; row < index.bookCount() && recentBooks.size() < CoverGridHomeUi::MAX_BOOKS; ++row) {
    RecentBook book;
    if (!index.readRecord(index.ordinalForRow(library::SortOrder::RecentDesc, row), record) ||
        !index.readPath(record, book.path))
      continue;
    if (std::any_of(recentBooks.begin(), recentBooks.end(),
                    [&](const RecentBook& existing) { return existing.path == book.path; }) ||
        RecentBooksStore::isMissing(book))
      continue;
    if (!index.readTitle(record, book.title) && !index.readName(record, book.title)) continue;
    index.readAuthor(record, book.author);
    if (index.ioFailed()) break;
    recentBooks.push_back(std::move(book));
  }
}

namespace {
// Owner: this translation unit, for the whole boot (HomeActivity is recreated on every return to Home). Holds books
// whose cover can never be made (no cover, unreadable); transient failures are not recorded so they are retried.
homemodel::CoverFailureList coverFailures;
}  // namespace

void HomeActivity::resolveGridCoverPaths() {
  for (auto& book : recentBooks) {
    if (coverFailures.contains(book.path)) {
      book.coverBmpPath.clear();
      continue;
    }
    if (!book.coverBmpPath.empty()) continue;
    // Constructors only derive cache paths; no metadata parsing or image generation.
    // Keep these large objects off the task stack and release each before the next book.
    if (FsHelpers::hasReflowableBookExtension(book.path)) {
      auto epub = makeUniqueNoThrow<Epub>(book.path, "/.crosspoint");
      if (!epub) {
        LOG_ERR("HOME", "OOM: EPUB thumbnail path");
        continue;
      }
      book.coverBmpPath = epub->getThumbBmpPath();
    } else if (FsHelpers::hasXtcExtension(book.path)) {
      auto xtc = makeUniqueNoThrow<Xtc>(book.path, "/.crosspoint");
      if (!xtc) {
        LOG_ERR("HOME", "OOM: XTC thumbnail path");
        continue;
      }
      book.coverBmpPath = xtc->getThumbBmpPath();
    }
  }
}

void HomeActivity::loadGridCover(RecentBook& book, int height, bool& showingLoading, Rect& popupRect) {
  if (coverFailures.contains(book.path)) {
    book.coverBmpPath.clear();
    return;
  }
  if (!book.coverBmpPath.empty() && Storage.exists(UITheme::getCoverThumbPath(book.coverBmpPath, height).c_str()))
    return;

  const auto showLoadingOnce = [&] {
    if (showingLoading) return;
    showingLoading = true;
    popupRect = GUI.drawPopup(renderer, tr(STR_LOADING_POPUP));
    GUI.fillPopupProgress(renderer, popupRect, 0);
  };

  // Only one parser lives at a time; EPUB/XTC objects exceed the stack budget.
  if (FsHelpers::hasReflowableBookExtension(book.path)) {
    auto epub = makeUniqueNoThrow<Epub>(book.path, "/.crosspoint");
    if (!epub) {
      LOG_ERR("HOME", "OOM: cover EPUB");
      return;
    }
    book.coverBmpPath = epub->getThumbBmpPath();
    if (Storage.exists(epub->getThumbBmpPath(height).c_str())) return;
    // A text book without a companion image has nothing to convert: no popup.
    if (Txt::isTxtOrMd(book.path) && Txt::findCompanionCoverImage(book.path).empty()) {
      coverFailures.add(book.path);
      book.coverBmpPath.clear();
      return;
    }
    showLoadingOnce();
    bool permanentFailure = false;
    if (epub->generateThumbBmpFromSource(height, &permanentFailure)) {
      return;
    }
    if (permanentFailure) coverFailures.add(book.path);
    book.coverBmpPath.clear();
    return;
  }
  if (FsHelpers::hasXtcExtension(book.path)) {
    auto xtc = makeUniqueNoThrow<Xtc>(book.path, "/.crosspoint");
    if (!xtc) {
      LOG_ERR("HOME", "OOM: cover XTC");
      return;
    }
    book.coverBmpPath = xtc->getThumbBmpPath();
    if (Storage.exists(xtc->getThumbBmpPath(height).c_str())) return;
    bool transientFailure = false;
    if (!xtc->load(&transientFailure)) {
      if (!transientFailure) coverFailures.add(book.path);
    } else {
      showLoadingOnce();
      if (xtc->generateThumbBmp(height)) return;
    }
  }
  book.coverBmpPath.clear();
}

bool HomeActivity::loadRecentCovers(int coverHeight) {
  recentsLoading = true;
  bool gridChanged = false;
  bool showingLoading = false;
  Rect popupRect;

  int progress = 0;
  for (RecentBook& book : recentBooks) {
    // The cover grid shares one slot size; generating at any other height
    // would rescale the dithered thumb at draw time and alias badly.
    const int thumbHeight = coverGridUi ? coverGridUi->thumbHeightFor() : coverHeight;
    if (coverGridUi) {
      const bool hadPath = !book.coverBmpPath.empty();
      loadGridCover(book, thumbHeight, showingLoading, popupRect);
      gridChanged = gridChanged || homemodel::gridCoverChanged(hadPath, !book.coverBmpPath.empty(), showingLoading);
      ++progress;
      if (showingLoading) GUI.fillPopupProgress(renderer, popupRect, progress * 100 / recentBooks.size());
      continue;
    }
    if (!book.coverBmpPath.empty() && !coverFailures.contains(book.path)) {
      std::string coverPath = UITheme::getCoverThumbPath(book.coverBmpPath, thumbHeight);
      if (!Storage.exists(coverPath.c_str())) {
        // If epub/txt/md, try to load the metadata for title/author and cover
        if (FsHelpers::hasReflowableBookExtension(book.path)) {
          Epub epub(book.path, "/.crosspoint");
          // Skip loading css since we only need metadata here
          epub.load(false, true);

          // Try to generate thumbnail image for Continue Reading card
          if (!showingLoading) {
            showingLoading = true;
            popupRect = GUI.drawPopup(renderer, tr(STR_LOADING_POPUP));
          }
          GUI.fillPopupProgress(renderer, popupRect, 10 + progress * (90 / recentBooks.size()));
          bool permanentFailure = false;
          bool success = epub.generateThumbBmp(thumbHeight, &permanentFailure);
          if (!success) {
            if (permanentFailure) coverFailures.add(book.path);
            RECENT_BOOKS.updateBook(book.path, book.title, book.author, "");
            book.coverBmpPath = "";
          }
          coverRendered = false;
          requestUpdate();
        } else if (FsHelpers::hasXtcExtension(book.path)) {
          // Handle XTC file
          Xtc xtc(book.path, "/.crosspoint");
          bool transientFailure = false;
          if (!xtc.load(&transientFailure)) {
            if (!transientFailure) coverFailures.add(book.path);
          } else {
            // Try to generate thumbnail image for Continue Reading card
            if (!showingLoading) {
              showingLoading = true;
              popupRect = GUI.drawPopup(renderer, tr(STR_LOADING_POPUP));
            }
            GUI.fillPopupProgress(renderer, popupRect, 10 + progress * (90 / recentBooks.size()));
            bool success = xtc.generateThumbBmp(thumbHeight);
            if (!success) {
              RECENT_BOOKS.updateBook(book.path, book.title, book.author, "");
              book.coverBmpPath = "";
            }
            coverRendered = false;
            requestUpdate();
          }
        }
      }
    }
    progress++;
  }

  recentsLoaded = true;
  recentsLoading = false;
  return gridChanged;
}

void HomeActivity::onEnter() {
  Activity::onEnter();

  hasOpdsServers = OPDS_STORE.hasServers();
  // Plugin System is the global opt-in. Once enabled, expose the Plugins entry
  // even when no SD plugins are installed yet so Plugin Hub can be installed
  // from inside the Plugins screen (or users can sideload plugins manually).
  hasPlugins = SETTINGS.pluginsEnabled != 0;

  const auto& metrics = UITheme::getInstance().getMetrics();
  // Landscape is desk mode's screen. It always shows the Flyleaf desk Home whatever the theme: the list
  // themes' Home does not fit 480 high, and one desk Home keeps desk mode consistent.
  const bool deskScreen = devicemodeui::isLandscape(renderer);
  if (!deskScreen && UITheme::getInstance().hasCoverGridHome()) {
    // Screen-lifetime interaction tables and component properties exceed the stack budget.
    coverGridUi = makeUniqueNoThrow<CoverGridHomeUi>(renderer);
    if (!coverGridUi) LOG_ERR("HOME", "OOM: cover grid UI; using standard home");
  }
  if (deskScreen || (!coverGridUi && UITheme::getInstance().hasFlyleafHome())) {
    flyleafUi = makeUniqueNoThrow<FlyleafHomeUi>(renderer);
    if (!flyleafUi) LOG_ERR("HOME", "OOM: Flyleaf home UI; using standard home");
  }
  loadRecentBooks(coverGridUi ? CoverGridHomeUi::MAX_BOOKS : flyleafUi ? 1 : metrics.homeRecentBooksCount);
  hasContinueReading = !recentBooks.empty();
  if (flyleafUi) {
    resolveGridCoverPaths();
    flyleafUi->begin(hasContinueReading ? &recentBooks.front() : nullptr);
    const int initial = flyleafUi->focusIndexOf(flyleafActionFor(initialMenuItem));
    selectorIndex = initial >= 0 ? initial : 0;
    requestUpdate();
    return;
  }
  if (coverGridUi) {
    fillCoverGridFromLibrary();
    resolveGridCoverPaths();
    coverGridUi->begin(recentBooks, hasLibrarySlot(), hasContinueReading);
  }

  const auto base = static_cast<int>(recentBooks.size());
  selectorIndex = initialMenuItem == HomeMenuItem::NONE ? 0 : base + menuItemToIndex(initialMenuItem, hasLibrarySlot());

  // Trigger first update
  requestUpdate();
}

void HomeActivity::onExit() {
  Activity::onExit();

  coverGridUi.reset();
  flyleafUi.reset();

  // Free the stored cover buffer if any
  freeCoverBuffer();
}

bool HomeActivity::storeCoverBuffer() {
  // render() must have already set the cover rect; without it we'd be back to
  // cloning the whole framebuffer.
  if (coverRectW <= 0 || coverRectH <= 0) return false;
  freeCoverBuffer();
  const size_t needed = renderer.getRegionByteSize(coverRectX, coverRectY, coverRectW, coverRectH);
  if (needed == 0) return false;
  coverBuffer = static_cast<uint8_t*>(malloc(needed));
  if (!coverBuffer) {
    LOG_ERR("HOME", "OOM: cover buffer (%u bytes)", (unsigned)needed);
    return false;
  }
  coverBufferSize = needed;
  if (!renderer.copyRegionToBuffer(coverRectX, coverRectY, coverRectW, coverRectH, coverBuffer, coverBufferSize)) {
    free(coverBuffer);
    coverBuffer = nullptr;
    coverBufferSize = 0;
    return false;
  }
  return true;
}

bool HomeActivity::restoreCoverBuffer() {
  if (!coverBuffer || coverRectW <= 0 || coverRectH <= 0) return false;
  return renderer.copyBufferToRegion(coverRectX, coverRectY, coverRectW, coverRectH, coverBuffer, coverBufferSize);
}

void HomeActivity::freeCoverBuffer() {
  if (coverBuffer) {
    free(coverBuffer);
    coverBuffer = nullptr;
  }
  coverBufferSize = 0;
  coverBufferStored = false;
}

void HomeActivity::loop() {
  if (flyleafUi) {
    loopFlyleaf();
    return;
  }
  const int menuCount = getMenuItemCount();
  const auto& metrics = UITheme::getInstance().getMetrics();

  auto activateSelection = [this] {
    if (selectorIndex < recentBooks.size()) {
      onRecentBookSelected(recentBooks[selectorIndex].path);
      return;
    }
    const int menuIndex = selectorIndex - static_cast<int>(recentBooks.size());
    switch (indexToMenuItem(menuIndex, hasLibrarySlot())) {
      case HomeMenuItem::FILE_BROWSER:
        onFileBrowserOpen();
        break;
      case HomeMenuItem::LIBRARY:
        onLibraryOpen();
        break;
      case HomeMenuItem::OPDS_BROWSER:  // the library slot
        hasPlugins ? onPluginsOpen() : onOpdsBrowserOpen();
        break;
      case HomeMenuItem::FILE_TRANSFER:
        onFileTransferOpen();
        break;
      case HomeMenuItem::POMODORO:
        onPomodoroOpen();
        break;
      case HomeMenuItem::EXPENSES:
        onExpensesOpen();
        break;
      case HomeMenuItem::SETTINGS_MENU:
        onSettingsOpen();
        break;
      case HomeMenuItem::MODE_TOGGLE:
        onModeToggle();
        break;
      default:
        break;
    }
  };

  // Cover grid home splits navigation by button group (see below); the flat
  // next/previous cycle is for the classic list home only.
  if (!coverGridUi) {
    buttonNavigator.onNext([this, menuCount] {
      selectorIndex = ButtonNavigator::nextIndex(selectorIndex, menuCount);
      requestUpdate();
    });

    buttonNavigator.onPrevious([this, menuCount] {
      selectorIndex = ButtonNavigator::previousIndex(selectorIndex, menuCount);
      requestUpdate();
    });
  }

  const auto swipe = mappedInput.wasSwipe();
  if (swipe == MappedInputManager::SwipeDir::Up) {
    selectorIndex = ButtonNavigator::nextIndex(selectorIndex, menuCount);
    requestUpdate();
    return;
  }
  if (swipe == MappedInputManager::SwipeDir::Down) {
    selectorIndex = ButtonNavigator::previousIndex(selectorIndex, menuCount);
    requestUpdate();
    return;
  }

  // Back is otherwise unused on the home menu: open the most recently read
  // book directly (recentBooks is most-recent-first and already pruned of
  // files missing from the SD card).
  if (mappedInput.wasReleased(MappedInputManager::Button::Back) && hasContinueReading && !recentBooks.empty()) {
    onRecentBookSelected(recentBooks[0].path);
    return;
  }

  if (coverGridUi) {
    const int touched = coverGridUi->selectedAction(mappedInput);
    if (touched >= 0 && touched < menuCount) {
      selectorIndex = touched;
      activateSelection();
      return;
    }
    if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
      activateSelection();
      return;
    }
    // Side page buttons walk the covers, front Left/Right walk the tabs
    // (selectorIndex is flat: books first, then the tab items). A press while
    // selection sits in the other band jumps into this band first.
    const int bookCount = static_cast<int>(recentBooks.size());
    const auto cycleBand = [this](const int base, const int count, const int dir) {
      if (count <= 0) return;
      int idx = selectorIndex - base;
      if (idx < 0 || idx >= count) {
        idx = dir > 0 ? 0 : count - 1;
      } else {
        idx = (idx + count + dir) % count;
      }
      selectorIndex = base + idx;
      requestUpdate();
    };
    buttonNavigator.onPressAndContinuous({MappedInputManager::Button::Up},
                                         [&cycleBand, bookCount] { cycleBand(0, bookCount, -1); });
    buttonNavigator.onPressAndContinuous({MappedInputManager::Button::Down},
                                         [&cycleBand, bookCount] { cycleBand(0, bookCount, +1); });
    buttonNavigator.onPressAndContinuous({MappedInputManager::Button::Left}, [this, &cycleBand] {
      const int bookCount = static_cast<int>(recentBooks.size());
      cycleBand(bookCount, getMenuItemCount() - bookCount, -1);
    });
    buttonNavigator.onPressAndContinuous({MappedInputManager::Button::Right}, [this, &cycleBand] {
      const int bookCount = static_cast<int>(recentBooks.size());
      cycleBand(bookCount, getMenuItemCount() - bookCount, +1);
    });
    return;
  }

  // Match the rendered cover grid, which lays tiles inside getContentArea()
  // (origin content.x + contentSidePadding, span content.width). Using
  // screen-relative getScreenWidth()/contentSidePadding here offset the touch
  // targets from the drawn covers by content.x on bezel-inset panels (EEGO A4).
  const Rect content = UITheme::getInstance().getContentArea(renderer);
  const int coverColumnCount = std::max(1, metrics.homeRecentBooksCount);
  const int recentCount = std::min(static_cast<int>(recentBooks.size()), coverColumnCount);
  const int coverColumnWidth = (content.width - 2 * metrics.contentSidePadding) / coverColumnCount;
  int touchedBook = -1;
  const auto coverTouch = mappedInput.colTouch(touchedBook, content.x + metrics.contentSidePadding, coverColumnWidth,
                                               recentCount, metrics.homeTopPadding,
                                               metrics.homeTopPadding + metrics.homeCoverTileHeight, coverColumnWidth);
  if (coverTouch != MappedInputManager::RowTouch::None) {
    if (coverTouch == MappedInputManager::RowTouch::Down) {
      if (selectorIndex != touchedBook) {
        selectorIndex = touchedBook;
        requestUpdate();
      }
    } else {
      selectorIndex = touchedBook;
      haptic_feedback::touchAction();
      activateSelection();
    }
    return;
  }

  const int menuTop = metrics.homeTopPadding + metrics.homeCoverTileHeight + metrics.homeMenuTopOffset;
  const int renderedMenuCount =
      menuCount - (metrics.homeContinueReadingInMenu ? 0 : static_cast<int>(recentBooks.size()));
  int menuRow = -1;
  // Row height from the theme, not the metrics table: RoundedRaff draws
  // font-derived rows and the touch grid must match the visuals exactly.
  const int menuRowHeight = GUI.getMenuRowHeight(renderer);
  const int touchableRows = displayedMenuRows > 0
                                ? std::min(renderedMenuCount - displayedMenuFirstRow, displayedMenuRows)
                                : renderedMenuCount;
  const auto menuTouch = mappedInput.rowTouch(menuRow, menuTop, menuRowHeight + metrics.menuSpacing, touchableRows, 0,
                                              INT32_MAX, menuRowHeight);
  if (menuTouch != MappedInputManager::RowTouch::None) {
    menuRow += displayedMenuFirstRow;
    const int touchedIndex =
        metrics.homeContinueReadingInMenu ? menuRow : menuRow + static_cast<int>(recentBooks.size());
    if (menuTouch == MappedInputManager::RowTouch::Down) {
      if (selectorIndex != touchedIndex) {
        selectorIndex = touchedIndex;
        requestUpdate();
      }
    } else {
      selectorIndex = touchedIndex;
      haptic_feedback::touchAction();
      activateSelection();
    }
    return;
  }

  if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
    activateSelection();
  }
}

void HomeActivity::render(RenderLock&&) {
  if (flyleafUi) {
    renderFlyleaf();
    return;
  }
  const auto& metrics = UITheme::getInstance().getMetrics();
  const auto pageWidth = renderer.getScreenWidth();
  const auto pageHeight = renderer.getScreenHeight();
  // Content columns clear the bezel insets on rounded panels. The header
  // self-insets in drawHeader, so only the cover/menu need it here.
  const Rect content = UITheme::getInstance().getContentArea(renderer);

  if (coverGridUi) {
    const auto drawGrid = [&] {
      renderer.clearScreen();
      coverGridUi->setSelection(selectorIndex);
      UITheme::getInstance().drawCoverGridHome(*coverGridUi);
      // Front Left/Right walk the tabs, so their hints read Left/Right; the
      // side page buttons (unhinted) walk the covers.
      const auto labels = mappedInput.mapLabels(hasContinueReading ? tr(STR_RESUME) : "", tr(STR_SELECT),
                                                tr(STR_DIR_LEFT), tr(STR_DIR_RIGHT));
      GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
    };
    drawGrid();
    // The slot height is remembered between visits, so a first layout pass or an orientation switch is the only
    // time the draw above used stale paths. Covers load before the panel is touched, then redraw into the framebuffer.
    const bool heightChanged = coverGridUi->takeThumbHeightChanged();
    if (heightChanged) {
      coverGridUi->refreshCoverPaths();
      recentsLoaded = false;
    }
    if (!recentsLoaded && !recentsLoading) {
      const bool coversChanged = loadRecentCovers(CoverGridHomeUi::THUMB_HEIGHT);
      // A Loading popup refreshes the panel itself; the redraw then paints the new covers before the final refresh.
      if (coversChanged || heightChanged) {
        coverGridUi->refreshCoverPaths();
        drawGrid();
        if (coverGridUi->takeThumbHeightChanged()) {
          coverGridUi->refreshCoverPaths();
          recentsLoaded = false;
          requestUpdate();
        }
      }
    }
    renderer.displayBuffer(cleanInitialRefresh && !firstRenderDone ? HalDisplay::HALF_REFRESH
                                                                   : HalDisplay::FAST_REFRESH);
    firstRenderDone = true;
    return;
  }
  renderer.clearScreen();
  bool bufferRestored = coverRendered && coverBufferStored && restoreCoverBuffer();

  // Band spans topPadding..homeTopPadding: the cover tile starts at the fixed
  // homeTopPadding, so the height must shrink by topPadding or the band (and a
  // centered title, e.g. RoundedRaff's book title) sinks into the tile.
  // Home is the stack root: no back button in its header.
  GUI.drawHeader(renderer, Rect{0, metrics.topPadding, pageWidth, metrics.homeTopPadding - metrics.topPadding},
                 metrics.homeContinueReadingInMenu && !recentBooks.empty() ? recentBooks[0].title.c_str() : nullptr,
                 nullptr, false);

  // Record the tile rect so storeCoverBuffer (called from the theme) knows
  // which sub-region of the framebuffer to snapshot. ~16 KB in Portrait
  // instead of the 48 KB full framebuffer the previous bind captured.
  coverRectX = content.x;
  coverRectY = metrics.homeTopPadding;
  coverRectW = content.width;
  coverRectH = metrics.homeCoverTileHeight;

  GUI.drawRecentBookCover(renderer, Rect{content.x, metrics.homeTopPadding, content.width, metrics.homeCoverTileHeight},
                          recentBooks, selectorIndex, coverRendered, coverBufferStored, bufferRestored,
                          std::bind(&HomeActivity::storeCoverBuffer, this));

  // Build menu items dynamically
  std::vector<const char*> menuItems = {
      tr(STR_BROWSE_FILES),
      tr(STR_LIBRARY),
      tr(STR_FILE_TRANSFER),
      tr(STR_POMODORO),
      tr(STR_HOME_EXPENSES),
      tr(STR_SETTINGS_TITLE),
      DEVICE_MODE.requested() == DeviceModeKind::Desk ? tr(STR_HANDHELD_MODE) : tr(STR_DESK_MODE)};
  // The last row switches modes, so its icon names the mode it switches to.
  const UIIcon modeIcon = DEVICE_MODE.requested() == DeviceModeKind::Desk ? Handheld : Desk;
  std::vector<UIIcon> menuIcons = {Folder, Library, Transfer, Timer, Text, Settings, modeIcon};

  if (hasLibrarySlot()) {
    menuItems.insert(menuItems.begin() + 2, hasPlugins ? tr(STR_PLUGINS) : tr(STR_OPDS_BROWSER));
    menuIcons.insert(menuIcons.begin() + 2, Plugins);
  }

  if (metrics.homeContinueReadingInMenu && !recentBooks.empty()) {
    // Insert Continue Reading at the top if enabled in theme
    menuItems.insert(menuItems.begin(), tr(STR_CONTINUE_READING));
    menuIcons.insert(menuIcons.begin(), Book);
  }

  // Tall cover tiles leave room for fewer rows than the menu has: scroll a window that follows the selection.
  const int menuTop = metrics.homeTopPadding + metrics.homeCoverTileHeight + metrics.homeMenuTopOffset;
  const int rowStep = GUI.getMenuRowHeight(renderer) + metrics.menuSpacing;
  const int totalRows = static_cast<int>(menuItems.size());
  menuVisibleRows = std::max(1, (pageHeight - metrics.buttonHintsHeight - menuTop + metrics.menuSpacing) / rowStep);
  const int menuSelected =
      metrics.homeContinueReadingInMenu ? selectorIndex : selectorIndex - static_cast<int>(recentBooks.size());
  if (menuSelected >= 0) {
    if (menuSelected < menuFirstRow) menuFirstRow = menuSelected;
    if (menuSelected >= menuFirstRow + menuVisibleRows) menuFirstRow = menuSelected - menuVisibleRows + 1;
  }
  menuFirstRow = std::clamp(menuFirstRow, 0, std::max(0, totalRows - menuVisibleRows));
  const int shownRows = std::min(menuVisibleRows, totalRows - menuFirstRow);

  GUI.drawButtonMenu(
      renderer,
      Rect{content.x, menuTop, content.width,
           pageHeight - (metrics.headerHeight + metrics.homeTopPadding + metrics.verticalSpacing +
                         metrics.homeMenuTopOffset + metrics.buttonHintsHeight)},
      shownRows, menuSelected - menuFirstRow,
      [&menuItems, this](int index) { return std::string(menuItems[index + menuFirstRow]); },
      [&menuIcons, this](int index) { return menuIcons[index + menuFirstRow]; });

  const auto labels = mappedInput.mapLabels(recentBooks.empty() ? "" : tr(STR_RESUME), tr(STR_SELECT), tr(STR_DIR_UP),
                                            tr(STR_DIR_DOWN));
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);

  renderer.displayBuffer(cleanInitialRefresh && !firstRenderDone ? HalDisplay::HALF_REFRESH : HalDisplay::FAST_REFRESH);
  displayedMenuFirstRow = menuFirstRow;
  displayedMenuRows = shownRows;

  if (!firstRenderDone) {
    firstRenderDone = true;
    requestUpdate();
  } else if (!recentsLoaded && !recentsLoading) {
    recentsLoading = true;
    const int themeThumbHeight = GUI.homeCoverThumbHeight(renderer);
    loadRecentCovers(themeThumbHeight > 0 ? themeThumbHeight : metrics.homeCoverHeight);
  }
}

void HomeActivity::moveFlyleafSelection(const int direction) {
  const int count = flyleafUi->focusCount();
  if (count <= 0) return;
  selectorIndex = direction > 0 ? ButtonNavigator::nextIndex(selectorIndex, count)
                                : ButtonNavigator::previousIndex(selectorIndex, count);
  flyleafSelectionVisible = true;
  requestUpdate();
}

void HomeActivity::runPomodoroCommand() {
  using homemodel::PomodoroCommand;
  const FocusSession& session = FOCUS.session();
  switch (homemodel::pomodoroCommandFor(session.phase(), session.status())) {
    case PomodoroCommand::Start:
      FOCUS.startWork();  // fails without a clock: the bar then reads "Set the clock first"
      break;
    case PomodoroCommand::Pause:
      FOCUS.pause();
      break;
    case PomodoroCommand::Resume:
      FOCUS.resume();
      break;
    case PomodoroCommand::StartBreak:
    case PomodoroCommand::StartWork:
      FOCUS.startNext();
      break;
  }
  requestUpdate();
}

void HomeActivity::performFlyleafAction(const homemodel::Action action) {
  using homemodel::Action;
  switch (action) {
    case Action::OpenBook:
      if (!recentBooks.empty()) onRecentBookSelected(recentBooks[0].path);
      break;
    case Action::ChooseBook:
    case Action::Library:
      onLibraryOpen();
      break;
    case Action::PomodoroPrimary:
      runPomodoroCommand();
      break;
    case Action::PomodoroOpen:
      onPomodoroOpen();
      break;
    case Action::Files:
      onFileBrowserOpen();
      break;
    case Action::Connect:
      onFileTransferOpen();
      break;
    case Action::Settings:
      onSettingsOpen();
      break;
    case Action::ToggleMode:
      onModeToggle();
      break;
    case Action::Tasks:
      onTasksOpen();
      break;
    case Action::Expenses:
      onExpensesOpen();
      break;
    case Action::TickTask1:
    case Action::TickTask2:
      // A tap on rows the screen has not shown yet is ignored; the reason a tick failed shows on the redraw.
      flyleafUi->tickTask(action == Action::TickTask1 ? 0 : 1);
      requestUpdate();  // FAST_REFRESH, like every Home redraw
      break;
    case Action::None:
      break;
  }
}

void HomeActivity::loopFlyleaf() {
  buttonNavigator.onNext([this] { moveFlyleafSelection(+1); });
  buttonNavigator.onPrevious([this] { moveFlyleafSelection(-1); });

  // Same shortcut as the other Home themes: Back opens the most recent book.
  if (mappedInput.wasReleased(MappedInputManager::Button::Back) && hasContinueReading && !recentBooks.empty()) {
    onRecentBookSelected(recentBooks[0].path);
    return;
  }

  // The host routes the tap against the controls the last render published (and fires the haptic).
  const auto tapped = flyleafUi->tappedAction(mappedInput);
  if (tapped != homemodel::Action::None) {
    performFlyleafAction(tapped);
    return;
  }

  if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
    performFlyleafAction(flyleafUi->focusAt(selectorIndex));
    return;
  }

  // The clock and the Pomodoro minutes redraw Home at most once a minute, and only while Home is
  // the visible screen (loop() does not run for a covered activity). Checked once a second.
  const unsigned long now = millis();
  if (!flyleafRedrawRequested && now - flyleafLastCheckMs >= 1000) {
    flyleafLastCheckMs = now;
    if (flyleafUi->needsRedraw()) {
      // The minute turned over: a new Day also changes Today's block (the file is read again only then).
      flyleafUi->reloadTasksIfDayChanged();
      flyleafRedrawRequested = true;
      requestUpdate();
    }
  }
}

void HomeActivity::renderFlyleaf() {
  flyleafRedrawRequested = false;
  renderer.clearScreen();
  flyleafUi->render(selectorIndex, flyleafSelectionVisible);
  // A reading session went unsaved because the clock isn't set (issue #55): a small line under the tiles.
  if (reading::clockHint().shouldShow(FocusService::now())) {  // portrait and the landscape desk screen
    const int hintWidth = renderer.getTextWidth(SMALL_FONT_ID, tr(STR_SET_CLOCK_HINT));
    renderer.drawText(SMALL_FONT_ID, (renderer.getScreenWidth() - hintWidth) / 2,
                      renderer.getScreenHeight() - renderer.getLineHeight(SMALL_FONT_ID) - 12, tr(STR_SET_CLOCK_HINT));
  }
  const std::string notice = flyleafUi->takeDeskNotice();
  if (!notice.empty()) GUI.drawPopup(renderer, notice.c_str());  // "Next: ...", or why the tick failed, once
  // FAST_REFRESH is also the minute tick: no flashing full refresh for a clock change.
  renderer.displayBuffer(cleanInitialRefresh && !firstRenderDone ? HalDisplay::HALF_REFRESH : HalDisplay::FAST_REFRESH);
  firstRenderDone = true;

  // The cover thumbnail is made after the first paint so Home appears at once. Without the PSRAM
  // cache the card is text-only and no thumbnail is made.
  if (!recentsLoaded && !recentsLoading) {
    recentsLoading = true;
    if (hasContinueReading && !recentBooks.empty() && flyleafUi->coverAvailable()) {
      bool showingLoading = false;
      Rect popupRect;
      const std::string shownCover = recentBooks[0].coverBmpPath;
      loadGridCover(recentBooks[0], FlyleafHomeUi::THUMB_HEIGHT, showingLoading, popupRect);
      // A thumbnail already on disk can fill in an empty path without the popup.
      flyleafUi->setCoverPath(recentBooks[0].coverBmpPath);
      if (showingLoading || recentBooks[0].coverBmpPath != shownCover) {
        requestUpdate();  // repaint over the popup or with the newly found thumbnail
      }
    }
    recentsLoaded = true;
    recentsLoading = false;
  }
}

void HomeActivity::onRecentBookSelected(const std::string& path) { activityManager.goToReader(path); }

void HomeActivity::onFileBrowserOpen() { activityManager.goToFileBrowser(); }

void HomeActivity::onLibraryOpen() { activityManager.goToLibrary(); }

void HomeActivity::onSettingsOpen() { activityManager.goToSettings(); }

void HomeActivity::onFileTransferOpen() { activityManager.goToFileTransfer(); }

void HomeActivity::onPomodoroOpen() { activityManager.goToPomodoro(); }

void HomeActivity::onTasksOpen() { activityManager.goToTasks(); }

void HomeActivity::onExpensesOpen() { activityManager.goToExpenses(); }

void HomeActivity::onModeToggle() {
  DEVICE_MODE.toggle();
  if (devicemodeui::syncPendingUiOrientation(renderer)) {
    // Rotated: the cover/menu snapshot and layout belong to the old orientation, so rebuild Home.
    activityManager.goHome(HomeMenuItem::MODE_TOGGLE);
    return;
  }
  requestUpdate();  // deferred or unchanged: only the label follows the mode
}

void HomeActivity::onOpdsBrowserOpen() { activityManager.goToBrowser(); }

void HomeActivity::onPluginsOpen() { activityManager.goToPlugins(hasOpdsServers); }
