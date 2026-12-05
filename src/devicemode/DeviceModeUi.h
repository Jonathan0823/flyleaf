#pragma once

#include <GfxRenderer.h>

#include <cstdint>

// Applies the device mode's UI orientation (Portrait in handheld mode, Landscape CCW in desk mode)
// to the renderer for every non-reader screen. The reader sets its own orientation.
namespace devicemodeui {

// True when the renderer's current orientation is wider than tall (desk mode's UI, or a landscape reader).
inline bool isLandscape(const GfxRenderer& renderer) { return renderer.getScreenWidth() > renderer.getScreenHeight(); }

// CrossPointSettings orientation value -> renderer orientation (Portrait for unknown values).
GfxRenderer::Orientation toRendererOrientation(uint8_t settingsOrientation);

// Sets the renderer to the mode's UI orientation and marks it applied. Takes no lock: call it at
// boot, or from code that already holds the RenderLock (activity onExit).
void applyUiOrientation(GfxRenderer& renderer);

// Applies a mode change that has not been rendered yet: takes the RenderLock, rotates, promotes the
// next refresh to a half refresh (no ghost of the old orientation) and requests a repaint. Does
// nothing while a book is open (the switch is deferred) or when nothing changed. True when it ran.
// Call from the main loop task, never while holding the RenderLock.
bool syncPendingUiOrientation(GfxRenderer& renderer);

}  // namespace devicemodeui
