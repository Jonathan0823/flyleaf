#pragma once

#include <mutex>

// A control that a screen draws inside the status-bar band (y < 44), such as the desk Home's Home
// icon. ActivityManager opens the control center on any tap in that band. Taps inside this rect are
// left for the screen's own control. The screen records the rect at draw time. It is cleared on
// activity exit and push, and by draws that have no such control, so an old rect never blocks the
// band on another screen. The render task writes the rect while the loop task reads it without the
// render lock, so one mutex guards every access. A reader always sees a whole rect, never a mix of
// the old and new coordinates.
namespace StatusBandTapExclusion {
namespace detail {
struct Rect {
  int x = 0;
  int y = 0;
  int w = 0;  // 0: no exclusion
  int h = 0;
};
inline std::mutex mutex;
inline Rect rect;
}  // namespace detail

inline void set(const int x, const int y, const int w, const int h) {
  const std::lock_guard<std::mutex> lock(detail::mutex);
  detail::rect = {x, y, w, h};
}

inline void clear() {
  const std::lock_guard<std::mutex> lock(detail::mutex);
  detail::rect.w = 0;
}

inline bool contains(const int tx, const int ty) {
  detail::Rect r;
  {
    const std::lock_guard<std::mutex> lock(detail::mutex);
    r = detail::rect;
  }
  return r.w > 0 && tx >= r.x && tx < r.x + r.w && ty >= r.y && ty < r.y + r.h;
}
}  // namespace StatusBandTapExclusion
