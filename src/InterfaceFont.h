#pragma once

class GfxRenderer;
class SdCardFontRegistry;

// Interface font from the SD card (Settings > Display > Interface Font). Loads the chosen vector
// (TTF/OTF) family as its own faces at the planned sizes (components/UiFontPlan.h) and registers
// them under SMALL_FONT_ID / UI_10_FONT_ID / UI_12_FONT_ID in place of the built-in Normal faces.
// A missing family, a failed load or an allocation failure keeps the built-in faces and logs it;
// the stored name is never cleared, so the font comes back with the card.
namespace interfacefont {

// Brings the registered interface fonts in line with SETTINGS.interfaceFontName and
// SETTINGS.uiTextSize. Does nothing when they already match. The caller holds the render lock
// when the render task may be drawing (settings screens); boot has no render task yet.
// Clears the font cache when the registered faces change.
void apply(GfxRenderer& renderer, const SdCardFontRegistry& registry);

// Asks the main loop to run apply() (and repaint the screen) soon. Thread-safe; for the web server, which
// must not touch the renderer from its handlers.
void requestApply();

// Tells the next apply() that font files on the card may have changed under the same family name (upload,
// delete, rescan): it reloads the faces and reopens the sources instead of keeping them. Thread-safe.
void markFilesChanged();

// Runs apply() when requested, under the render lock. Returns true when it ran, so the caller can request a
// repaint. Call from the main loop only.
bool applyIfRequested(GfxRenderer& renderer, const SdCardFontRegistry& registry);

// Called by the reader font system before its master unloads or reloads: when the interface faces
// borrow the master (same family), destroys them and shows the built-in faces. Does nothing
// otherwise. The caller must follow up with apply() once the master is back (or gone).
void releaseShared(GfxRenderer& renderer);

}  // namespace interfacefont
