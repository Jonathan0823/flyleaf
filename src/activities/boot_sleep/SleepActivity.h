#pragma once
#include <string>

#include "activities/Activity.h"

class Bitmap;
class GfxRenderer;
class HalFile;

// Draws a screen-ready BMP (screen-sized, at most 2 bpp) full screen through the sleep-screen pipeline.
// Returns false, drawing nothing, when the file is missing or not screen-ready.
bool drawScreenReadySleepBmp(GfxRenderer& renderer, const char* path);

class SleepActivity final : public Activity {
 public:
  explicit SleepActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, bool fromTimeout = false,
                         bool orientationRedraw = false)
      : Activity("Sleep", renderer, mappedInput),
        fromTimeout(fromTimeout),
        orientationRedraw(orientationRedraw),
        frameOrientation(renderer.getOrientation()) {}
  void onEnter() override;

 private:
  void renderDefaultSleepScreen() const;
  void renderCustomSleepScreen() const;
  bool renderCustomSleepBmp(const std::string& path) const;
  void renderCoverSleepScreen() const;
  void renderBitmapSleepScreen(const Bitmap& bitmap, bool preserveBackground = false) const;
  bool renderSleepOverlayFile(HalFile& file, const char* pathForLog) const;
  bool renderTransparentOverlayPng(const std::string& path) const;
  bool renderSleepOverlayPath(const std::string& path) const;
  void renderLastScreenSleepScreen() const;
  void renderTransparentCustomSleepScreen() const;
  void renderBlankSleepScreen() const;

  bool fromTimeout = false;
  // A boot only to redraw the sleep screen after the device turned over: no popup, same custom image.
  bool orientationRedraw = false;
  // The orientation of the frame still on the panel. Captured at construction, before the previous activity's
  // teardown restores the UI orientation (a reader exit, say), so overlays on the retained frame match it.
  GfxRenderer::Orientation frameOrientation;
  // Cover + Transparent: the cover under the overlay, and the same cover while its gray planes are redrawn.
  mutable const Bitmap* overlayCover = nullptr;
  mutable const Bitmap* overlayGrayCover = nullptr;
};
