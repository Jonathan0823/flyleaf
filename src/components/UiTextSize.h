#pragma once

#include <cstdint>

class GfxRenderer;

// Interface text size (Settings > Display). Every UI screen draws through three
// font ids (fontIds.h): SMALL_FONT_ID for secondary text, UI_10_FONT_ID for body
// text and UI_12_FONT_ID for titles. The ids are fixed; this module registers the
// built-in Noto Sans Normal faces under them, so every page, hand-drawn or FreeInkUI,
// changes size together. Reader fonts are not affected. The sizes come from the interface
// font plan (UiFontPlan.h): only Normal (8 / 10 / 12 pt) is built in, so a stored Small or
// Large renders as Normal until a TTF interface font unlocks it.
namespace uitextsize {

struct PointSizes {
  uint8_t small;
  uint8_t body;
  uint8_t title;
};

// Planned point sizes of the interface fonts.
PointSizes current();

// Whether the Interface Text Size row is shown in Display settings.
bool textSizeRowVisible();

// Registers the current tier's faces under the three UI font ids. Call once at boot
// before any UI font is used, and again after SETTINGS.uiTextSize changes; a call
// with the tier already applied does nothing.
void apply(GfxRenderer& renderer);

}  // namespace uitextsize
