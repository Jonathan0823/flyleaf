#include "FlyleafStyle.h"

#include <GfxRenderer.h>

#include <string>

#include "MonthNavRow.h"
#include "fontIds.h"

namespace flyleafstyle {

void card(const GfxRenderer& r, const int x, const int y, const int w, const int h, const bool selected,
          const int radius) {
  r.drawRoundedRect(x, y, w, h, selected ? kSelectedOutline : kOutline, radius, true);
}

void filledCard(const GfxRenderer& r, const int x, const int y, const int w, const int h, const int radius) {
  r.fillRoundedRect(x, y, w, h, radius, Color::Black);
}

void focusRing(const GfxRenderer& r, const int x, const int y, const int w, const int h, const int grow,
               const int radius, const int thickness, const bool black) {
  r.drawRoundedRect(x - grow, y - grow, w + 2 * grow, h + 2 * grow, thickness, radius, black);
}

void primaryButton(const GfxRenderer& r, const int x, const int y, const int w, const int h, const char* label,
                   const bool focused) {
  r.fillRoundedRect(x, y, w, h, kButtonRadius, Color::Black);
  monthnav::drawCentered(r, UI_10_FONT_ID, x, y, w, h, label, false, EpdFontFamily::BOLD);
  if (focused) focusRing(r, x, y, w, h, kRingGrow, kCardRadius);
}

void sectionRule(const GfxRenderer& r, const int x, const int y, const int w) {
  r.drawLine(x, y, x + w, y, kRuleThickness, true);
}

void labelValue(const GfxRenderer& r, const int x, const int labelY, const int valueY, const char* label,
                const char* value) {
  r.drawText(SMALL_FONT_ID, x, labelY, label, true, EpdFontFamily::REGULAR);
  r.drawText(UI_10_FONT_ID, x, valueY, value, true, EpdFontFamily::BOLD);
}

void sectionLabel(const GfxRenderer& r, const int fontId, const int x, const int baseline, const char* text,
                  const int maxWidth) {
  if (r.getTextAdvanceX(fontId, text, EpdFontFamily::REGULAR, kTracking) > maxWidth) {
    const std::string fitted = r.truncatedText(fontId, text, maxWidth, EpdFontFamily::REGULAR);
    r.drawText(fontId, x, baseline - r.getFontAscenderSize(fontId), fitted.c_str(), true, EpdFontFamily::REGULAR);
    return;
  }
  r.drawText(fontId, x, baseline - r.getFontAscenderSize(fontId), text, true, EpdFontFamily::REGULAR,
             BidiUtils::BidiBaseDir::AUTO, kTracking);
}

}  // namespace flyleafstyle
