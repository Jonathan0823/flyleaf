#pragma once

#include <cstdint>

#include "components/UiFontPlan.h"

class GfxRenderer;

// Interface text size (Settings > Display). Every UI screen draws through three
// font ids (fontIds.h): SMALL_FONT_ID for secondary text, UI_10_FONT_ID for body
// text and UI_12_FONT_ID for titles. The ids are fixed; this module registers the
// built-in Noto Sans Normal faces under them, so every page, hand-drawn or FreeInkUI,
// changes size together. Reader fonts are not affected. The sizes come from the interface
// font plan (UiFontPlan.h): only Normal (8 / 10 / 12 pt) is built in, so a stored Small or
// Large renders as Normal until a TTF interface font unlocks it.
namespace uitextsize {

// The built-in Normal faces under ids of their own. They stay registered at all times so that a TTF
// interface font (which holds the three UI ids) can fall back to them for scripts it lacks.
inline constexpr int kBuiltInSmallFontId = 0x5B1D0A01;
inline constexpr int kBuiltInBodyFontId = 0x5B1D0A02;
inline constexpr int kBuiltInTitleFontId = 0x5B1D0A03;

// Makes the built-in face ids the script fallback of the three UI ids (TTF interface font active).
void setBuiltInScriptFallbacks(GfxRenderer& renderer);
// Drops those fallbacks (the UI ids hold the built-in faces themselves again).
void clearBuiltInScriptFallbacks(GfxRenderer& renderer);

using PointSizes = uifont::PointSizes;

// Planned point sizes of the interface fonts.
PointSizes current();

// Whether the Interface Text Size row is shown in Display settings.
bool textSizeRowVisible();

// Registers the built-in faces under the three UI font ids at boot, before any UI font is used.
// Does nothing once applied; the interface font (InterfaceFont.h) handles later changes.
void apply(GfxRenderer& renderer);

// Registers the built-in faces now, replacing whatever holds the three ids (a TTF interface font
// that was dropped). Clears the font cache. Call under the render lock once the UI is running.
void registerBuiltIn(GfxRenderer& renderer);

// What InterfaceFont found for the stored family: on the card as a vector family (present) and its faces
// registered (loaded). The interface font plan counts the family only when both hold.
void setInterfaceFontState(bool present, bool loaded);

}  // namespace uitextsize
