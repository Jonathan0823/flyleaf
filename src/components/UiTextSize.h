#pragma once

#include <cstdint>

class GfxRenderer;

// Interface text size (Settings > Display). Every UI screen draws through three
// font ids (fontIds.h): SMALL_FONT_ID for secondary text, UI_10_FONT_ID for body
// text and UI_12_FONT_ID for titles. The ids are fixed; this module registers the
// built-in Noto Sans faces (the reader's default family) of the chosen tier under them, so every page, hand-drawn
// or FreeInkUI, changes size together. Reader fonts are not affected.
//
//   Small  :  7 /  9 / 11 pt
//   Normal :  8 / 10 / 12 pt   (default)
//   Large  : 10 / 12 / 14 pt
namespace uitextsize {

struct PointSizes {
  uint8_t small;
  uint8_t body;
  uint8_t title;
};

// Point sizes of the tier in SETTINGS.uiTextSize (out-of-range values read as Normal).
PointSizes current();

// Registers the current tier's faces under the three UI font ids. Call once at boot
// before any UI font is used, and again after SETTINGS.uiTextSize changes; a call
// with the tier already applied does nothing.
void apply(GfxRenderer& renderer);

}  // namespace uitextsize
