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
