<!--
DRAFT for the next release. The version isn't decided yet (0.10.0 or 1.0.0).
Before publishing: rename this file to docs/releases/vX.Y.Z.md, replace X.Y.Z
below, set [flyleaf] version in platformio.ini, and delete this comment.

Covers v0.9.0..3729757 (main):
- #200 FreeInk SDK sync for CrossPoint 2.1.0 (merged)
- #208 Tier 1 reader performance, closes #199, #201-#207 (merged)
- #217 Tier 2 images, covers, sleep and library, closes #209-#216 (merged)
- #228 TTF fonts and touch fixes (merged)
- #235 Interface font on the SD card, closes #229-#234 (merged)
- #236 Wi-Fi safety note and Flyleaf wording in the docs (merged)
- #237 Week starts on setting (merged)
- #238 Currency setting for Expenses, closes #193 (merged)
- #248 First-run setup, closes #197, #241, #242 (merged)
- #249 Expenses Summary fold, 24 categories, note picker, closes #239, #240, #243-#247 (merged)
- #258 Translatable Desk date, AM/PM and seed Categories, closes #250-#252 (merged)
To append later: git log --first-parent --oneline 3729757..main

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
- First-run setup: remove settings.json from the SD card, boot, go through all four steps with buttons and with touch, and press Back at each step
- Expenses Summary and Add (#249): all four orientations, category pages with both bottom rows, button-only navigation, swipe to turn Summary pages, the note picker with and without past notes
- Currency: pick USD, add 4.50 on the keypad and on the web page, check Summary cards with long amounts, change the currency and confirm old Expenses keep their own symbol
- Week starts on: the Month calendar, Summary, Habits, the Stats weekly total and the Task repeat picker after changing it, with the clock not set
- Language (#258): Desk Home date and 12-hour clock in English; a new device (no categories file) seeds its categories; Other shows translated on the device and the web page and still saves as Other
-->
## Flyleaf X.Y.Z

Less waiting: pages, books, Home covers, images, the library and the sleep screen all load faster. This release brings in the speed work from CrossPoint 2.1.0 and an updated display and SD card driver.

### New
- **First-run setup:** a new device (or one with a blank SD card) asks for Language, Timezone, Currency and Week starts on the first time it starts, each opening on its current value. Confirm keeps the highlighted value and goes on; Back skips the rest and keeps the defaults. It shows only once, and devices that already have settings never see it.
- **Expenses Summary, more categories:** in Summary → By Category, categories that don't fit fold into one "+N others" row. Tap the section (or press Confirm) to expand it: the chart and cards hide to make room, and the list pages by swiping or with Next/Previous. Back collapses it before leaving.
- **24 Expense categories:** up from 12 (Other is always last). Adding an Expense shows 12 categories a page with a ‹ 1/2 › row; swipe or use the buttons to change page. The web page uses the same 24.
- **Note picker:** after you choose a category the device lists that category's recent notes, so you don't have to type. Pick one, choose "Save without note", or "Type…" to use the keyboard. The same picker opens from More → Note and from the Day list.
- **Interface font:** menus and lists can use a TTF font from the SD card (Settings → Display → Interface Font), with Interface Text Size to match. Only the Normal size is built in, so the firmware is about 385 KB smaller. Pick Built-in to go back. If the chosen font is missing, the built-in one is used, and letters the font doesn't have are drawn with the built-in one. The web Settings page offers the same choice.
- **Currency for Expenses:** pick your currency in Settings → General → Currency (30 to choose from, rupiah stays the default). Amounts can have cents where the currency uses them: the keypad gets a . key, and the Expenses web page takes decimals too. Each Expense keeps the currency it was saved in, and changing the setting never changes saved Expenses. Totals, Summary and the calendar add up only the selected currency and show "+N in other currencies" when others exist.
- **Week starts on:** choose Monday, Sunday or Saturday in Settings → System → Clock (or the web Settings page). The Expenses and Habits calendars, the weekly total on Stats and the Task repeat picker follow it. It works without the clock being set.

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
- **SD card TTF fonts:** page turns stay fast because glyphs are kept between pages, up to five pages ahead are prepared, and fonts stream from the card instead of being copied into memory.
- **Ready for translation:** the Desk Home date, AM and PM, and the starting Expense categories (Food, Transport, Shopping, Bills, Health, Fun) can now be translated. A new device creates its categories in its language, and Other shows in the device language on the device and the web page. Most languages still show these in English until translators add them.
- **Taps on Home:** a tap opens a cover or menu row in one refresh, and the touch controller wakes the device from its short idle sleep, so taps respond sooner.

### Fixed
- **Saving before sleep:** changes still being written to the SD card are finished before the device sleeps or starts a USB file transfer.
- **Touch:** fewer missed or late taps after the touch controller fixes.
- **EPUBs whose cover page has no picture:** Home now treats them as books without a cover instead of trying again each time.

### Good to know
- **OPDS logins:** your OPDS username and password are only sent to the catalog server you set up. A download, licence or cover from another server gets no login, the same as CrossPoint 2.1.0. If a catalog keeps its books on another server that needs the login, those downloads now fail.
- **Wi-Fi and SD card:** Wi-Fi transmit power is capped at 17 dBm and the SD card runs at 20 MHz, the same as Seeed's own firmware.
- A book whose cover couldn't be made is tried again after a restart.
- Expenses in a currency other than rupiah are stored in the smallest unit (4.50 USD is saved as 450). Going back to an older version would read them as rupiah, so stay on this version if you use another currency.
- Thai baht, UAE dirham and Saudi riyal show their code (THB, AED, SAR) because the font has no symbol for them.
- Categories you already have keep their names; only a new device gets translated ones. Other is still saved as Other, so switching language changes only how it's shown.
- Large and Small interface text now need a font on the SD card; without one they show at Normal.
- **Web page has no login:** anyone on the same Wi-Fi, or on the device's open hotspot, can see Tasks, Habits, Expenses and the SD card's files while File Transfer is running. Use a trusted network and stop File Transfer when you're done.
- Your Tasks, Habits, Expenses, Pomodoro Presets and reading stats carry over from 0.9.

### Install
Flash `flyleaf-X.Y.Z-sticky.bin` by Wi-Fi update, SD card (Settings → System → SD Card Firmware Update) or USB. Wi-Fi installs the newest release only, so choose an older version by SD card or USB.

**Full changelog:** https://github.com/Jonathan0823/flyleaf/compare/v0.9.0...vX.Y.Z
