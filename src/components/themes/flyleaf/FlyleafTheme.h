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

// Subclasses LyraTheme and overrides nothing yet: this issue changes metrics only.
class FlyleafTheme : public LyraTheme {};
