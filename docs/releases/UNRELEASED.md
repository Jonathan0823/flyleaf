<!--
DRAFT for the next release. The version isn't decided yet (0.10.0 or 1.0.0).
Before publishing: rename this file to docs/releases/vX.Y.Z.md, replace X.Y.Z
below, set [flyleaf] version in platformio.ini, and delete this comment.

Covers v0.9.0..182723d (perf/tier2-2.1.0):
- #200 FreeInk SDK sync for CrossPoint 2.1.0 (merged)
- #208 Tier 1 reader performance, closes #199, #201-#207 (merged)
- #217 Tier 2 images, covers, sleep and library, closes #209-#216 (merged)
- #228 TTF fonts and touch fixes (merged)
- #235 Interface font on the SD card, closes #229-#234 (open)
To append later: git log --first-parent --oneline 182723d..main

Not checked on a Sticky yet, so confirm before release:
- page-turn and first-open timing, before and after
- AA page turns (ghosting, darkness), image pages
- four quick Next presses during a refresh, also across a chapter
- toolbar opened during a page turn
- Home percentages (EPUB, TXT, finished book), Cover Grid with new and coverless books
- sleep image from a large folder, a save just before sleep, File Transfer over Wi-Fi
- an OPDS download
- the ESP32-S3 image kernels have only been built, never run on the device
- Interface Font: pick DejaVuSans/Ubuntu on a Sticky, change Interface Text Size, remove the font file and reboot, Hebrew/Arabic file names, web Settings page
- touch after the GT911 fixes
-->
## Flyleaf X.Y.Z

Less waiting: pages, books, Home covers, images, the library and the sleep screen all load faster. This release brings in the speed work from CrossPoint 2.1.0 and an updated display and SD card driver.

### Improved
- **Page turns:** pages with grey text (antialiasing) draw both grey shades in one pass, so they appear sooner. Pages with images draw as before.
- **Quick presses:** press Next or Previous several times while the screen is refreshing, and up to four turns are kept and applied together in one refresh.
- **Opening a book for the first time:** the book is opened once while it's being prepared, not once for each step.
- **Toolbar:** opening the toolbar during a page turn draws it once.
- **SD card fonts:** letters are loaded from the card in batches when a chapter is prepared, and the memory they use is freed afterwards.
- **Home:** reading progress shows without opening each book. Books without a cover are no longer checked again on every visit, and the Loading popup only appears when a cover is really being made.
- **Cover Grid:** with its covers ready, the grid draws once instead of refreshing as each cover appears. It redraws only if a cover changed.
- **Images and covers:** PNG covers are made faster, BMP images are read from the card in large chunks, and JPEG, GIF and PNG images draw a whole row at a time.
- **Library:** scanning folders on the SD card is quicker, especially with many folders.
- **Sleep screen:** a random sleep image is chosen without checking every image in the folder first, so a big folder no longer slows down going to sleep.
- **Display driver:** refresh timing and grey text are tuned for the Sticky's screen, and the screen's memory moved out of the device's small internal memory, leaving more room for everything else.

- **Interface font:** menus and lists can use a TTF font from the SD card (Settings → Display → Interface Font), with Interface Text Size to match. Only the Normal size is built in, so the firmware is about 385 KB smaller. Pick Built-in to go back. If the chosen font is missing, the built-in one is used.

### Fixed
- **Saving before sleep:** changes still being written to the SD card are finished before the device sleeps or starts a USB file transfer.
- **Touch and TTF fonts:** the touch fixes and TTF font handling from #228.
- **EPUBs whose cover page has no picture:** Home now treats them as books without a cover instead of trying again each time.

### Good to know
- **OPDS logins:** your OPDS username and password are only sent to the catalog server you set up. A download, licence or cover from another server gets no login, the same as CrossPoint 2.1.0. If a catalog keeps its books on another server that needs the login, those downloads now fail.
- **Wi-Fi and SD card:** Wi-Fi transmit power is capped at 17 dBm and the SD card runs at 20 MHz, the same as Seeed's own firmware.
- A book whose cover couldn't be made is tried again after a restart.
- Large and Small interface text now need a font on the SD card; without one they show at Normal.
- Your Tasks, Habits, Expenses, Pomodoro Presets and reading stats carry over from 0.9.

### Install
Flash `flyleaf-X.Y.Z-sticky.bin` by Wi-Fi update, SD card (Settings → System → SD Card Firmware Update) or USB. Wi-Fi installs the newest release only, so choose an older version by SD card or USB.

**Full changelog:** https://github.com/Jonathan0823/flyleaf/compare/v0.9.0...vX.Y.Z
