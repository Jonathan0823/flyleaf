#pragma once

#include <algorithm>

// Geometry for the Flyleaf desk (landscape) header: one 56 px row with the clock centred.
// Pure arithmetic so it can be unit-tested on the host.
namespace FlyleafHeader {
constexpr int kSlimHeight = 56;
constexpr int kSlimRule = 2;
constexpr int kSlimButton = 48;  // back button box; its touch box stays well above 40 px
constexpr int kGap = 8;          // minimum space between the title / label and the clock

// Width the battery glyph (plus optional percent label) takes; labelWidth < 0 means no label.
constexpr int batteryReserve(const int glyphWidth, const int labelWidth, const int labelGap) {
  return glyphWidth + 2 + (labelWidth >= 0 ? labelGap + labelWidth : 0);
}

// Right edge the title must stop at so it never reaches the centred clock.
constexpr int titleLimitRight(const int bandX, const int bandWidth, const int clockWidth) {
  return bandX + (bandWidth - clockWidth) / 2 - kGap;
}

struct LabelZone {
  int left;
  int right;
  int width;
};

// Space for the right label: after the centred clock, before the battery.
constexpr LabelZone labelZone(const int bandX, const int bandWidth, const int edgeInset, const int batteryWidth,
                              const int clockWidth) {
  const int left = bandX + (bandWidth + clockWidth) / 2 + kGap;
  const int right = bandX + bandWidth - edgeInset - batteryWidth - kGap;
  return LabelZone{left, right, right > left ? right - left : 0};
}
}  // namespace FlyleafHeader
