# Home mockups (ticket #41)

Hand-drawn SVG sources plus PNGs rendered with `rsvg-convert`. Palette is the panel's 4 grays only: #000000, #555555, #AAAAAA, #FFFFFF. Font: Ubuntu (same family as the firmware UI fonts, assumed ~150 dpi: ubuntu_8 ~17 px, ubuntu_10 ~21 px, ubuntu_12 ~25 px). PNG anti-aliasing adds intermediate grays; the SVG sources use only the 4 levels.

Real metrics from Lyra: 20 px side padding, 40 px front button hint bar, hint buttons 80x40 at positions 58/146/254/342 (portrait). In desk mode (Landscape CCW, native panel orientation) UITheme::getScreenSafeArea removes the hint bar from the RIGHT edge (width -= 40), so hints are drawn as a vertical strip at x 760..800 with Back at the bottom and Down at the top. This differs from the ticket text "buttons on top" and needs the owner's confirmation.

| File | Size | Shows |
|---|---|---|
| handheld-home-book.svg/png | 480x800 | Continue reading card selected, menu list, Desk mode entry |
| handheld-home-no-book-prompt.svg/png | 480x800 | "Choose a book" prompt card instead of Continue card |
| handheld-home-no-book-hidden.svg/png | 480x800 | Card hidden, menu starts at top |
| desk-home-idle.svg/png | 800x480 | Pomodoro idle, book present |
| desk-home-working.svg/png | 800x480 | Pomodoro working, ends 11:07 |
| desk-home-paused.svg/png | 800x480 | Pomodoro paused (gray progress) |
| desk-home-idle-no-book.svg/png | 800x480 | Idle, no book: Reading row prompts "Choose a book" |

Note: the large desk clock (~104 px) is larger than any built-in UI font (max ubuntu_12), so desk Home will need a new big-digit font or scaled digit glyphs.

## Round 2: dashboard Home proposals (round2/)

Handheld Home as a dashboard of finger-sized tiles (all >= 100 px). The Sticky is touch, so no on-screen button-hint bar is drawn (round 1 hint bars/strip were wrong). Files are in `round2/`, SVG + PNG, 4 grays only.

| File (.svg/.png) | Option | Shows |
|---|---|---|
| handheld-A-tiles-book | A Tile grid | 2-col equal tiles: Continue reading (cover/title/%), Pomodoro idle, Library, Files, File Transfer, Settings, Desk mode, OPDS |
| handheld-A-tiles-no-book | A Tile grid | No book yet: first tile becomes "Choose a book" |
| handheld-A-tiles-pomodoro | A Tile grid | Pomodoro tile inverted, "18:42 left" with progress |
| handheld-B-widgets-book | B Widgets + tiles | Big clock/date/battery, Continue reading card, Pomodoro widget with Start, 3x2 small tiles |
| handheld-B-widgets-no-book | B Widgets + tiles | No book yet: card prompts "Choose a book" |
| handheld-B-widgets-pomodoro | B Widgets + tiles | Pomodoro widget running with Pause |
| handheld-C-hero-book | C Hero + grid | Large hero tile with big cover and %, Pomodoro tile, compact 3x2 icon grid |
| handheld-C-hero-pomodoro | C Hero + grid | Pomodoro tile running, "18:42 left" |
| desk-home-idle | Desk (list style) | 800x480, Pomodoro idle, book present, no hint strip |
| desk-home-working | Desk (list style) | Pomodoro working, ends 11:07 |
| desk-home-paused | Desk (list style) | Pomodoro paused (gray progress) |
| desk-home-idle-no-book | Desk (list style) | Idle, no book: Reading card prompts "Choose a book" |
| desk-home-tiles | Desk, tile language of A | Clock left; Pomodoro (running), Continue reading, Library, Files, Settings, Handheld mode tiles |
