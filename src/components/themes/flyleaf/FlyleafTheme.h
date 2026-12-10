#pragma once

#include "FlyleafHeader.h"
#include "components/themes/lyra/LyraTheme.h"

// Flyleaf theme metrics: Lyra with the Flyleaf shape language (24 px margins, black-fill
// selection, radius 10-12). Handheld header metrics stay as Lyra's; desk uses the slim row (deskValues).
namespace FlyleafMetrics {
constexpr ThemeMetrics make() {
  ThemeMetrics m = LyraMetrics::values;
  m.contentSidePadding = 24;
  m.listInset = 24;
  m.listSelectionStyle = static_cast<int>(freeink::ui::SelectionStyle::InvertFill);  // black row, white text
  m.listRowRadius = 10;
  m.popupFrameThickness = 2;
  m.popupCornerRadius = 12;
  m.controlRadius = 10;
  m.sheetRadius = 12;
  m.capsuleRadius = 12;
  return m;
}
constexpr ThemeMetrics values = make();

// Desk (landscape): the header is one 56 px row (back + title left, clock centred, right label and
// battery right, 2 px rule). Handheld keeps Lyra's 84 px header.
constexpr ThemeMetrics makeDesk() {
  ThemeMetrics m = make();
  m.headerHeight = FlyleafHeader::kSlimHeight;
  m.headerUnderlineSize = FlyleafHeader::kSlimRule;
  m.headerClockCentered = true;
  m.headerTitleBold = true;
  return m;
}
constexpr ThemeMetrics deskValues = makeDesk();
}  // namespace FlyleafMetrics

// Subclasses LyraTheme: the button hints in the Home button shape (same positions and labels), the sub-header on
// Flyleaf's margin, and the desk header: one row with the status chrome centred on it, and a right label placed
// by hand so it clears the centred clock.
class FlyleafTheme : public LyraTheme {
 public:
  void drawButtonHints(GfxRenderer& renderer, const char* btn1, const char* btn2, const char* btn3,
                       const char* btn4) const override;
  void drawSideButtonHints(const GfxRenderer& renderer, const char* topBtn, const char* bottomBtn) const override;
  void applyHeaderStatus(const GfxRenderer& renderer, freeink::ui::HeaderProps& props) const override;
  void drawSubHeader(const GfxRenderer& renderer, Rect rect, const char* label,
                     const char* rightLabel = nullptr) const override;
  void drawHeader(const GfxRenderer& renderer, Rect rect, const char* title, const char* subtitle = nullptr,
                  bool backButton = true) const override;
};
