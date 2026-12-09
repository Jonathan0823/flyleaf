#include "MonthNavRow.h"

#include <I18n.h>

#include <cstdio>
#include <cstring>

#include "fontIds.h"

namespace monthnav {

void listItem(const char* csv, int index, char* out, size_t outSize) {
  out[0] = '\0';
  const char* p = csv;
  for (int i = 0; i < index && p != nullptr; ++i) {
    p = strchr(p, ',');
    if (p != nullptr) ++p;
  }
  if (p == nullptr) return;
  const char* end = strchr(p, ',');
  size_t n = end != nullptr ? static_cast<size_t>(end - p) : strlen(p);
  if (n >= outSize) n = outSize - 1;
  memcpy(out, p, n);
  out[n] = '\0';
}

void drawCentered(const GfxRenderer& renderer, int fontId, int x, int y, int w, int h, const char* text, bool black,
                  EpdFontFamily::Style style) {
  const int tw = renderer.getTextWidth(fontId, text, style);
  const int th = renderer.getLineHeight(fontId);
  renderer.drawText(fontId, x + (w - tw) / 2, y + (h - th) / 2, text, black, style);
}

void draw(const GfxRenderer& renderer, const Row& row, const int year, const int month, const bool showNext,
          const bool rounded) {
  char monthName[24];
  listItem(tr(STR_HABITS_MONTHS), month - 1, monthName, sizeof(monthName));
  char title[48];
  snprintf(title, sizeof(title), "%s %d", monthName, year);
  const int rightX = row.left + row.width - row.arrowW;
  const auto box = [&](const int x) {
    if (rounded) {
      renderer.drawRoundedRect(x, row.y, row.arrowW, row.height, 2, 8, true);
    } else {
      renderer.drawRect(x, row.y, row.arrowW, row.height, true);
    }
  };
  box(row.left);
  drawCentered(renderer, UI_10_FONT_ID, row.left, row.y, row.arrowW, row.height, "<", true, EpdFontFamily::BOLD);
  if (showNext) {
    box(rightX);
    drawCentered(renderer, UI_10_FONT_ID, rightX, row.y, row.arrowW, row.height, ">", true, EpdFontFamily::BOLD);
  }
  drawCentered(renderer, UI_10_FONT_ID, row.left + row.arrowW, row.y, row.width - 2 * row.arrowW, row.height, title,
               true, EpdFontFamily::BOLD);
}

bool hit(const Row& row, const int x, const int y, int& delta) {
  delta = 0;
  if (y < row.y || y >= row.y + row.height) return false;
  if (x >= row.left && x < row.left + row.arrowW) delta = -1;
  if (x >= row.left + row.width - row.arrowW && x < row.left + row.width) delta = 1;
  return true;
}

}  // namespace monthnav
