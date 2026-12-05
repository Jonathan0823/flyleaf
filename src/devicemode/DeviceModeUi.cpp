#include "DeviceModeUi.h"

#include <HalDisplay.h>

#include "CrossPointSettings.h"
#include "DeviceModeService.h"
#include "activities/ActivityManager.h"
#include "activities/RenderLock.h"

namespace devicemodeui {

GfxRenderer::Orientation toRendererOrientation(const uint8_t settingsOrientation) {
  switch (settingsOrientation) {
    case CrossPointSettings::LANDSCAPE_CW:
      return GfxRenderer::Orientation::LandscapeClockwise;
    case CrossPointSettings::INVERTED:
      return GfxRenderer::Orientation::PortraitInverted;
    case CrossPointSettings::LANDSCAPE_CCW:
      return GfxRenderer::Orientation::LandscapeCounterClockwise;
    case CrossPointSettings::PORTRAIT:
    default:
      return GfxRenderer::Orientation::Portrait;
  }
}

void applyUiOrientation(GfxRenderer& renderer) {
  renderer.setOrientation(toRendererOrientation(DEVICE_MODE.uiOrientation()));
  DEVICE_MODE.markUiOrientationApplied();
}

bool syncPendingUiOrientation(GfxRenderer& renderer) {
  // A deferred switch changes active() only after the reader closed, so the stack is clear by then.
  if (!DEVICE_MODE.uiOrientationPending() || activityManager.isReaderActivity()) return false;

  {
    RenderLock lock;
    const GfxRenderer::Orientation target = toRendererOrientation(DEVICE_MODE.uiOrientation());
    if (renderer.getOrientation() != target) {
      // Stale hit rects must not meet the new coordinate transform: the next render reopens routing.
      activityManager.closeTouchRouting();
      renderer.setOrientation(target);
      // The old frame is in the other orientation: clear its ghost with the next refresh.
      renderer.promoteNextRefresh(HalDisplay::HALF_REFRESH);
    }
    DEVICE_MODE.markUiOrientationApplied();
  }
  activityManager.requestUpdate();
  return true;
}

}  // namespace devicemodeui
