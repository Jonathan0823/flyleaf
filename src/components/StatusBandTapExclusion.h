#pragma once

// A control that a screen draws inside the status-bar band (y < 44), such as the desk Home's Home
// icon. ActivityManager opens the control center on any tap in that band. Taps inside this rect are
// left for the screen's own control. The screen records the rect at draw time. It is cleared on
// activity exit and push, and by draws that have no such control, so an old rect never blocks the
// band on another screen. Same threading as HeaderBackTapTarget: the render task writes, the loop
// task reads, and no lock is taken.
namespace StatusBandTapExclusion {
inline int x = 0;
inline int y = 0;
inline int w = 0;
inline int h = 0;

inline void set(const int newX, const int newY, const int newW, const int newH) {
  x = newX;
  y = newY;
  w = newW;
  h = newH;
}

inline void clear() { w = 0; }

inline bool contains(const int tx, const int ty) { return w > 0 && tx >= x && tx < x + w && ty >= y && ty < y + h; }
}  // namespace StatusBandTapExclusion
