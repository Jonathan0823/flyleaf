#pragma once

#include <cstddef>

// Geometry of the Stats cards (Flyleaf style), pure so it can be tested on the host. Cards sit in a grid: one column on
// a handheld portrait screen, two on a desk (landscape) screen.
namespace statslayout {

constexpr int kTwoColumnMinWidth = 600;  // content width from which the cards go two to a row

struct Grid {
  int columns;
  int cardW;
  int gap;
};

inline Grid grid(const int contentWidth, const int gap) {
  const int columns = contentWidth >= kTwoColumnMinWidth ? 2 : 1;
  return {columns, (contentWidth - (columns - 1) * gap) / columns, gap};
}

// Left edge of the card in column `col`, given the content's left edge.
inline int cardX(const Grid& g, const int left, const int col) { return left + col * (g.cardW + g.gap); }

// Height of `count` cards laid out in the grid, `cardH` each.
inline int cardsHeight(const Grid& g, const int count, const int cardH) {
  const int rows = (count + g.columns - 1) / g.columns;
  return rows <= 0 ? 0 : rows * cardH + (rows - 1) * g.gap;
}

// Height of the whole body: Today (a label, a rule and one card) then This week (a label, a rule and two cards).
inline int bodyHeight(const Grid& g, const int labelH, const int ruleGap, const int cardH, const int sectionGap) {
  const int head = labelH + ruleGap + ruleGap;
  return head + cardsHeight(g, 1, cardH) + sectionGap + head + cardsHeight(g, 2, cardH);
}

// Upper-cases ASCII letters of `src` into `dst` (truncating); other bytes are copied unchanged.
inline void toCapitals(const char* src, char* dst, const size_t cap) {
  size_t i = 0;
  for (; src[i] != '\0' && i + 1 < cap; i++) {
    const char c = src[i];
    dst[i] = (c >= 'a' && c <= 'z') ? static_cast<char>(c - 'a' + 'A') : c;
  }
  if (cap > 0) dst[i] = '\0';
}

}  // namespace statslayout
