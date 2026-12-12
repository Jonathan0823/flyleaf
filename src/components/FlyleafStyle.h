#pragma once

#include <EpdFontFamily.h>

#include <cstddef>
#include <cstdint>

class GfxRenderer;

// The Flyleaf look as a few constants and drawing primitives, shared by every Flyleaf screen (Home, Pomodoro, Stats,
// Tasks, Expenses) so no screen copies the numbers. Everything draws straight to the renderer and allocates nothing,
// except sectionLabel's rare truncation fallback.
namespace flyleafstyle {

constexpr int kOutline = 2;           // every card, button and tile outline
constexpr int kSelectedOutline = 5;   // a selected card thickens its own outline
constexpr int kCardRadius = 12;       // book card, Pomodoro bar, tiles
constexpr int kSmallCardRadius = 10;  // Summary and stat cards, buttons
constexpr int kChipRadius = 6;        // rings round icons, links and rows; the desk's outlined command
constexpr int kRuleThickness = 2;
constexpr int kRingGrow = 3;     // a focus ring sits this far outside its button
constexpr int8_t kTracking = 2;  // extra space between the letters of a spaced-capitals label

// A card outline, 2 px (5 px when selected). A filled card cannot thicken its outline: use focusRing around it.
void card(const GfxRenderer& r, int x, int y, int w, int h, bool selected = false, int radius = kCardRadius);

// A solid black rounded box (a selected tile or bar).
void filledCard(const GfxRenderer& r, int x, int y, int w, int h, int radius = kCardRadius);

// A ring just outside the box, grown by `grow` on every side.
void focusRing(const GfxRenderer& r, int x, int y, int w, int h, int grow, int radius, int thickness = kOutline,
               bool black = true);

// The main button: black fill, white bold UI_10 label, and a focus ring at -3/+6 when focused.
void primaryButton(const GfxRenderer& r, int x, int y, int w, int h, const char* label, bool focused);

// A horizontal rule, kRuleThickness px.
void sectionRule(const GfxRenderer& r, int x, int y, int w);

// A SMALL label with a bold UI_10 value; the two y values are the text tops.
void labelValue(const GfxRenderer& r, int x, int labelY, int valueY, const char* label, const char* value);

// A section label in spaced capitals (the caller passes the capitals). One drawText call, so right-to-left text still
// resolves; plain truncated text when the spaced form does not fit. `baseline` is the text baseline.
void sectionLabel(const GfxRenderer& r, int fontId, int x, int baseline, const char* text, int maxWidth);

// An outlined secondary button: 2 px outline, radius kSmallCardRadius, a SMALL label centered and cut to fit (no
// allocation).
void secondaryButton(const GfxRenderer& r, int x, int y, int w, int h, const char* label);

// Copies `text` into `out` (`size` bytes) and cuts it as fitInPlace does; `out` is empty when `maxWidth` <= 0.
void fitInto(const GfxRenderer& r, int fontId, EpdFontFamily::Style style, const char* text, int maxWidth, char* out,
             size_t size);

// Upper-cases the ASCII letters of `src` into `dst` (truncating to `cap` bytes); other bytes are copied unchanged.
inline void asciiCapitals(const char* src, char* dst, const size_t cap) {
  if (cap == 0) return;
  size_t i = 0;
  for (; src != nullptr && src[i] != '\0' && i + 1 < cap; ++i) {
    const char c = src[i];
    dst[i] = (c >= 'a' && c <= 'z') ? static_cast<char>(c - 'a' + 'A') : c;
  }
  dst[i] = '\0';
}

// Cuts `text` (a buffer of `size` bytes) in place, on a UTF-8 boundary with an ellipsis, until it is at most
// `maxWidth` wide.
void fitInPlace(const GfxRenderer& r, int fontId, EpdFontFamily::Style style, char* text, size_t size, int maxWidth);

// A three-column stat strip: 1 px rules above and below, 1 px dividers, and per column a spaced SMALL label
// (capitals), a bold value in `valueFontId` and a SMALL caption, each centered and cut to fit. The block is centered
// in `h`; no allocation.
struct StatCell {
  const char* label;
  const char* value;
  const char* caption;
};
constexpr int kStatColumns = 3;
constexpr int kStatStripHeight = 76;  // a strip with a 12 pt value, as on the Today planner (Normal text size)
constexpr int kDateBlockHeight = 92;  // the Today planner's date block above its strip
// Strip height for the current UI fonts: kStatStripHeight at Normal text size, taller when the
// label, value and caption lines need it (Large interface text).
int statStripHeight(const GfxRenderer& r, int valueFontId);
void statStrip(const GfxRenderer& r, int x, int y, int w, int h, const StatCell (&cells)[kStatColumns],
               int valueFontId);

// A thick arc (the open countdown ring's time left, or its 2 px track): the part of the ring of outer radius `outerR`
// and width `thickness` between `startDeg` and `startDeg + sweepDeg`, degrees clockwise from 12 o'clock. Draws row
// runs straight to the renderer and allocates nothing. Flat ends.
void thickArc(const GfxRenderer& r, int cx, int cy, int outerR, int thickness, int startDeg, int sweepDeg,
              bool black = true);

}  // namespace flyleafstyle
