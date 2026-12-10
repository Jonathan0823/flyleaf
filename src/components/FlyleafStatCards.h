#pragma once

#include <cstddef>

// Pure helpers for the Flyleaf stat cards (label over a bold value), used by Habit detail. No renderer here, so they
// are host-tested.
namespace flyleafcards {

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
