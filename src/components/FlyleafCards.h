#pragma once

#include <cstddef>

// Pure geometry and text helpers for Flyleaf cards (Stats grid, Habit detail streak cards). No renderer here, so they
// are host-tested.
namespace flyleafcards {

constexpr int kTwoColumnMinWidth = 600;  // content width from which a card grid goes two to a row

struct Column {
  int x = 0;
  int w = 0;
};

// Column `index` of `count` equal cards across [left, left + width), `gap` apart. The last card takes the rounding
// remainder, so the row always ends on the right edge.
constexpr Column column(const int left, const int width, const int gap, const int count, const int index) {
  if (count <= 1 || index < 0 || index >= count) return {left, width};
  const int w = (width - gap * (count - 1)) / count;
  const int x = left + index * (w + gap);
  return {x, index == count - 1 ? left + width - x : w};
}

// A card grid: one column on a handheld portrait screen, two on a desk (landscape) screen.
struct Grid {
  int columns;
  int cardW;
  int gap;
};

constexpr Grid grid(const int contentWidth, const int gap) {
  const int columns = contentWidth >= kTwoColumnMinWidth ? 2 : 1;
  return {columns, (contentWidth - (columns - 1) * gap) / columns, gap};
}

// Left edge of the card in column `col`, given the content's left edge.
constexpr int cardX(const Grid& g, const int left, const int col) { return left + col * (g.cardW + g.gap); }

// Height of `count` cards laid out in the grid, `cardH` each.
constexpr int cardsHeight(const Grid& g, const int count, const int cardH) {
  const int rows = (count + g.columns - 1) / g.columns;
  return rows <= 0 ? 0 : rows * cardH + (rows - 1) * g.gap;
}

// Splits a "Label: value" translation at its first ':' into `label` (copied, cut to fit) and the value (the returned
// pointer into `text`, leading spaces skipped). With no ':' the label is empty and the whole text is the value.
inline const char* splitLabelValue(const char* text, char* label, const size_t labelSize) {
  if (label != nullptr && labelSize > 0) label[0] = '\0';
  if (text == nullptr) return "";
  const char* colon = text;
  while (*colon != '\0' && *colon != ':') ++colon;
  if (*colon == '\0') return text;
  if (label != nullptr && labelSize > 0) {
    size_t n = static_cast<size_t>(colon - text);
    if (n > labelSize - 1) n = labelSize - 1;
    for (size_t i = 0; i < n; ++i) label[i] = text[i];
    label[n] = '\0';
  }
  const char* value = colon + 1;
  while (*value == ' ') ++value;
  return value;
}

}  // namespace flyleafcards
