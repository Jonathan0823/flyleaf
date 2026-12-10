#pragma once

#include "components/themes/lyra/LyraTheme.h"

// Flyleaf theme metrics: Lyra with the Flyleaf shape language (24 px margins, black-fill
// selection, radius 10-12). Header metrics stay as Lyra's; the header is unchanged for now.
namespace FlyleafMetrics {
constexpr ThemeMetrics make() {
  ThemeMetrics m = LyraMetrics::values;
  m.contentSidePadding = 24;
  m.listInset = 24;
  m.listSelectionStyle = 0;  // invert fill (black row, white text)
  m.listRowRadius = 10;
  m.popupFrameThickness = 2;
  m.popupCornerRadius = 12;
  m.controlRadius = 10;
  m.sheetRadius = 12;
  m.capsuleRadius = 12;
  return m;
}
constexpr ThemeMetrics values = make();
}  // namespace FlyleafMetrics

// Subclasses LyraTheme: metrics above, plus the button hints drawn in the Home button shape (same positions and labels).
class FlyleafTheme : public LyraTheme {
 public:
  void drawButtonHints(GfxRenderer& renderer, const char* btn1, const char* btn2, const char* btn3,
                       const char* btn4) const override;
  void drawSideButtonHints(const GfxRenderer& renderer, const char* topBtn, const char* bottomBtn) const override;
};
