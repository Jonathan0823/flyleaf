#include "FlyleafStyle.h"

#include <GfxRenderer.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

#include "FlyleafArc.h"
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
  r.fillRoundedRect(x, y, w, h, kSmallCardRadius, Color::Black);
  monthnav::drawCentered(r, UI_10_FONT_ID, x, y, w, h, label, false, EpdFontFamily::BOLD);
  if (focused) focusRing(r, x, y, w, h, kRingGrow, kCardRadius);
}

int statStripHeight(const GfxRenderer& r, const int valueFontId) {
  constexpr int kPadding = 12;  // air above and below the three lines
  return std::max(kStatStripHeight, r.getLineHeight(SMALL_FONT_ID) * 2 + r.getLineHeight(valueFontId) + kPadding);
}

void statStrip(const GfxRenderer& r, const int x, const int y, const int w, const int h,
               const StatCell (&cells)[kStatColumns], const int valueFontId) {
  r.drawLine(x, y, x + w - 1, y, true);
  r.drawLine(x, y + h - 1, x + w - 1, y + h - 1, true);
  const int smallH = r.getLineHeight(SMALL_FONT_ID);
  const int valueH = r.getLineHeight(valueFontId);
  const int blockTop = y + (h - smallH * 2 - valueH) / 2;
  const int colW = w / kStatColumns;
  for (int i = 0; i < kStatColumns; ++i) {
    const int cx = x + i * colW;
    const int cw = i == kStatColumns - 1 ? x + w - cx : colW;
    if (i > 0) r.drawLine(cx, y, cx, y + h - 1, true);
    char label[32];
    snprintf(label, sizeof(label), "%s", cells[i].label);  // field label: small, sentence case
    fitInPlace(r, SMALL_FONT_ID, EpdFontFamily::REGULAR, label, sizeof(label), cw - 8);
    char value[24];
    fitInto(r, valueFontId, EpdFontFamily::BOLD, cells[i].value, cw - 8, value, sizeof(value));
    char caption[40];
    fitInto(r, SMALL_FONT_ID, EpdFontFamily::REGULAR, cells[i].caption, cw - 8, caption, sizeof(caption));
    monthnav::drawCentered(r, SMALL_FONT_ID, cx, blockTop, cw, smallH, label, true, EpdFontFamily::REGULAR);
    monthnav::drawCentered(r, valueFontId, cx, blockTop + smallH, cw, valueH, value, true, EpdFontFamily::BOLD);
    monthnav::drawCentered(r, SMALL_FONT_ID, cx, blockTop + smallH + valueH, cw, smallH, caption, true,
                           EpdFontFamily::REGULAR);
  }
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

void fitInPlace(const GfxRenderer& r, const int fontId, const EpdFontFamily::Style style, char* text, const size_t size,
                const int maxWidth) {
  if (text == nullptr || size < 5 || maxWidth <= 0) return;
  if (r.getTextWidth(fontId, text, style) <= maxWidth) return;
  size_t len = strnlen(text, size - 1);
  const auto back = [&] {
    if (len == 0) return;
    --len;
    while (len > 0 && (static_cast<unsigned char>(text[len]) & 0xC0) == 0x80) --len;
  };
  while (len + 4 > size) back();
  for (;;) {
    memcpy(text + len, "\xe2\x80\xa6", 4);  // U+2026 and the terminator
    if (len == 0 || r.getTextWidth(fontId, text, style) <= maxWidth) return;
    back();
  }
}

void fitInto(const GfxRenderer& r, const int fontId, const EpdFontFamily::Style style, const char* text,
             const int maxWidth, char* out, const size_t size) {
  if (size == 0) return;
  out[0] = '\0';
  if (text == nullptr || maxWidth <= 0) return;
  snprintf(out, size, "%s", text);
  fitInPlace(r, fontId, style, out, size, maxWidth);
}

void secondaryButton(const GfxRenderer& r, const int x, const int y, const int w, const int h, const char* label) {
  card(r, x, y, w, h, false, kSmallCardRadius);
  char fitted[48];
  snprintf(fitted, sizeof(fitted), "%s", label != nullptr ? label : "");
  fitInPlace(r, SMALL_FONT_ID, EpdFontFamily::REGULAR, fitted, sizeof(fitted), w - 12);
  monthnav::drawCentered(r, SMALL_FONT_ID, x, y, w, h, fitted, true, EpdFontFamily::REGULAR);
}

void thickArc(const GfxRenderer& r, const int cx, const int cy, const int outerR, const int thickness,
              const int startDeg, const int sweepDeg, const bool black) {
  if (sweepDeg <= 0 || thickness <= 0 || outerR <= 0) return;
  const int innerR = std::max(0, outerR - thickness);
  const int outer2 = outerR * outerR;
  const int inner2 = innerR * innerR;
  const flyleafarc::Span span(startDeg, sweepDeg);
  for (int dy = -outerR; dy <= outerR; ++dy) {
    const int xo = static_cast<int>(std::sqrt(static_cast<float>(outer2 - dy * dy)));
    // Scans dx in [from, to], filling each run of pixels inside the wedge with one fillRect.
    const auto scan = [&](const int from, const int to) {
      int runStart = 0;
      int runLen = 0;
      for (int dx = from; dx <= to; ++dx) {
        if (span.contains(dx, dy)) {
          if (runLen == 0) runStart = dx;
          ++runLen;
        } else if (runLen > 0) {
          r.fillRect(cx + runStart, cy + dy, runLen, 1, black);
          runLen = 0;
        }
      }
      if (runLen > 0) r.fillRect(cx + runStart, cy + dy, runLen, 1, black);
    };
    if (dy > -innerR && dy < innerR) {
      // Through the hole: the left piece, then the right piece (the middle is not part of the ring).
      const int xi = static_cast<int>(std::sqrt(static_cast<float>(inner2 - dy * dy)));
      scan(-xo, -xi - 1);
      scan(xi + 1, xo);
    } else {
      scan(-xo, xo);
    }
  }
}

}  // namespace flyleafstyle
