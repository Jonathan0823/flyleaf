#pragma once

#include <EpdFontFamily.h>

#include <cstdint>

class GfxRenderer;

// The Flyleaf look as a few constants and drawing primitives, shared by Home, Expenses and Summary (and the screens
// that follow) so no screen copies the numbers. Everything draws straight to the renderer and allocates nothing,
// except sectionLabel's rare truncation fallback.
namespace flyleafstyle {

constexpr int kOutline = 2;          // every card, button and tile outline
constexpr int kSelectedOutline = 5;  // a selected card thickens its own outline
constexpr int kCardRadius = 12;      // book card, Pomodoro bar, tiles
constexpr int kSmallCardRadius = 10;  // Summary cards, small buttons
constexpr int kButtonRadius = 10;
constexpr int kChipRadius = 6;        // rings round icons, links and rows; the desk's outlined command
constexpr int kRuleThickness = 2;
constexpr int kRingGrow = 3;          // a focus ring sits this far outside its button
constexpr int8_t kTracking = 2;          // extra space between the letters of a spaced-capitals label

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

}  // namespace flyleafstyle
