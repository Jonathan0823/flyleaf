#pragma once

#include <cmath>

// Pure geometry of the open countdown ring (#122): angles, the arc's sweep for whole minutes, and a point-in-arc test.
// No firmware headers, so it is host-tested. Angles are degrees, clockwise from 12 o'clock, so 0 is the top, 90 the
// right, 180 the bottom and 270 the left. Screen y grows downwards.
namespace flyleafarc {

constexpr int kStartDeg = 225;     // the ring starts bottom-left,
constexpr int kSweepDeg = 270;     // runs over the top and ends bottom-right (135), leaving a 90 degree gap at the bottom
constexpr int kTickSegments = 9;   // tick marks every 30 degrees: kTickSegments + 1 of them, end to end

// The sweep of the time-left arc for whole minutes: the full ring at a full phase, nothing at zero. The arc is drawn
// from the start, so it shrinks back towards it as the minutes fall.
inline int sweepForMinutes(const int minutesLeft, const int phaseMinutes, const int fullSweep = kSweepDeg) {
  if (phaseMinutes <= 0 || minutesLeft <= 0) return 0;
  if (minutesLeft >= phaseMinutes) return fullSweep;
  return (minutesLeft * fullSweep + phaseMinutes / 2) / phaseMinutes;
}

inline int normalizeDeg(int deg) {
  deg %= 360;
  return deg < 0 ? deg + 360 : deg;
}

// Where an arc from startDeg sweeping sweepDeg degrees clockwise ends, in [0, 360).
inline int endAngle(const int startDeg, const int sweepDeg) { return normalizeDeg(startDeg + sweepDeg); }

// The angle of tick `index` (0..kTickSegments), spread evenly over the full ring.
inline int tickAngle(const int index) { return normalizeDeg(kStartDeg + index * kSweepDeg / kTickSegments); }

struct Point {
  int x = 0;
  int y = 0;
};

// The pixel at `radius` from (cx, cy) in direction `deg`.
inline Point pointAt(const int cx, const int cy, const int radius, const int deg) {
  const float rad = static_cast<float>(deg) * (3.14159265f / 180.0f);
  return Point{cx + static_cast<int>(std::lround(static_cast<float>(radius) * std::sin(rad))),
               cy - static_cast<int>(std::lround(static_cast<float>(radius) * std::cos(rad)))};
}

// Whether a pixel offset (dx, dy) from the ring's centre lies in the angular wedge of the arc. No trig per pixel: the
// two edge directions are worked out once, then each test is two cross products.
class Span {
 public:
  Span(const int startDeg, const int sweepDeg) : sweep(sweepDeg) {
    const float a0 = static_cast<float>(startDeg) * (3.14159265f / 180.0f);
    const float a1 = static_cast<float>(startDeg + sweepDeg) * (3.14159265f / 180.0f);
    x0 = std::sin(a0);
    y0 = -std::cos(a0);
    x1 = std::sin(a1);
    y1 = -std::cos(a1);
  }

  bool contains(const int dx, const int dy) const {
    if (sweep <= 0) return false;
    if (sweep >= 360) return true;
    const float px = static_cast<float>(dx);
    const float py = static_cast<float>(dy);
    const float fromStart = x0 * py - y0 * px;  // > 0: the pixel is clockwise of the start edge
    const float toEnd = px * y1 - py * x1;      // > 0: the end edge is clockwise of the pixel
    if (sweep <= 180) return fromStart >= 0 && toEnd >= 0;
    return !(fromStart < 0 && toEnd < 0);  // a wide arc is everything but the (narrow) gap
  }

 private:
  int sweep;
  float x0, y0, x1, y1;
};

}  // namespace flyleafarc
