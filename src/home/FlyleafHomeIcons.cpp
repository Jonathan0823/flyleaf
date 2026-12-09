#include "FlyleafHomeIcons.h"

#include <GfxRenderer.h>

#include <cmath>
#include <cstdlib>

namespace flyleafhome {
namespace {

constexpr int STROKE = 3;
constexpr double PI_VALUE = 3.14159265358979323846;

// Draws in design units: (ox, oy) is the box origin, scale is percent.
class Pen {
 public:
  Pen(const GfxRenderer& renderer, const int ox, const int oy, const int scalePercent, const bool black)
      : renderer(renderer), ox(ox), oy(oy), scale(scalePercent / 100.0), black(black) {}

  void line(const double x1, const double y1, const double x2, const double y2) const {
    const int ax = px(x1);
    const int ay = py(y1);
    const int bx = px(x2);
    const int by = py(y2);
    // Thicken across the line's minor axis; the renderer's own width overload only thickens vertically.
    const bool shallow = std::abs(bx - ax) >= std::abs(by - ay);
    const int width = thickness();
    for (int i = 0; i < width; ++i) {
      const int o = i - width / 2;
      if (shallow) {
        renderer.drawLine(ax, ay + o, bx, by + o, black);
      } else {
        renderer.drawLine(ax + o, ay, bx + o, by, black);
      }
    }
  }

  void polyline(const double (*pts)[2], const int count, const bool closed) const {
    for (int i = 0; i + 1 < count; ++i) line(pts[i][0], pts[i][1], pts[i + 1][0], pts[i + 1][1]);
    if (closed && count > 2) line(pts[count - 1][0], pts[count - 1][1], pts[0][0], pts[0][1]);
  }

  void rect(const double x1, const double y1, const double x2, const double y2) const {
    const double pts[4][2] = {{x1, y1}, {x2, y1}, {x2, y2}, {x1, y2}};
    polyline(pts, 4, true);
  }

  // Arc of radius r from degrees a0 to a1 (y points down, so 270 is straight up), as short segments.
  void arc(const double cx, const double cy, const double r, const double a0, const double a1) const {
    constexpr int SEGMENTS = 12;
    double prevX = cx + r * std::cos(a0 * PI_VALUE / 180.0);
    double prevY = cy + r * std::sin(a0 * PI_VALUE / 180.0);
    for (int i = 1; i <= SEGMENTS; ++i) {
      const double t = (a0 + (a1 - a0) * i / SEGMENTS) * PI_VALUE / 180.0;
      const double x = cx + r * std::cos(t);
      const double y = cy + r * std::sin(t);
      line(prevX, prevY, x, y);
      prevX = x;
      prevY = y;
    }
  }

  void ellipse(const double cx, const double cy, const double rx, const double ry) const {
    constexpr int SEGMENTS = 40;
    double prevX = cx + rx;
    double prevY = cy;
    for (int i = 1; i <= SEGMENTS; ++i) {
      const double t = 2.0 * PI_VALUE * i / SEGMENTS;
      const double x = cx + rx * std::cos(t);
      const double y = cy + ry * std::sin(t);
      line(prevX, prevY, x, y);
      prevX = x;
      prevY = y;
    }
  }

 private:
  const GfxRenderer& renderer;
  int ox;
  int oy;
  double scale;
  bool black;

  int px(const double v) const { return ox + static_cast<int>(std::lround(v * scale)); }
  int py(const double v) const { return oy + static_cast<int>(std::lround(v * scale)); }
  // Half size and below (the Pomodoro button's play/pause glyph) keeps the mockup's 2 px stroke.
  int thickness() const {
    if (scale >= 1.1) return STROKE + 1;
    return scale <= 0.5 ? STROKE - 1 : STROKE;
  }
};

}  // namespace

void drawIcon(const GfxRenderer& renderer, const Icon icon, const int x, const int y, const bool black,
              const int scalePercent) {
  const Pen pen(renderer, x, y, scalePercent, black);
  switch (icon) {
    case Icon::Pomodoro:
      // Lucide "timer" at twice its 24 px grid: the crown, the dial and a hand towards two o'clock.
      pen.line(20, 4, 28, 4);
      pen.ellipse(24, 28, 16, 16);
      pen.line(24, 28, 30, 22);
      break;
    case Icon::Library: {
      pen.rect(6, 8, 15, 40);
      pen.rect(17, 8, 26, 40);
      const double lean[4][2] = {{29, 12}, {37, 10}, {43, 38}, {35, 40}};
      pen.polyline(lean, 4, true);
      break;
    }
    case Icon::Files: {
      const double folder[6][2] = {{4, 12}, {18, 12}, {22, 17}, {44, 17}, {44, 40}, {4, 40}};
      pen.polyline(folder, 6, true);
      break;
    }
    case Icon::Connect:
      // Wi-Fi fan: three arcs opening upward over a dot.
      pen.arc(24, 40, 11, 225, 315);
      pen.arc(24, 40, 21, 225, 315);
      pen.arc(24, 40, 32, 225, 315);
      pen.ellipse(24, 40, 2, 2);
      break;
    case Icon::Settings: {
      pen.ellipse(24, 24, 14, 14);
      pen.ellipse(24, 24, 5, 5);
      for (int i = 0; i < 8; ++i) {
        const double a = PI_VALUE / 4.0 * i;
        pen.line(24 + 14 * std::cos(a), 24 + 14 * std::sin(a), 24 + 20 * std::cos(a), 24 + 20 * std::sin(a));
      }
      break;
    }
    case Icon::Desk:
      pen.rect(4, 11, 44, 33);
      pen.line(18, 42, 30, 42);
      pen.line(24, 33, 24, 42);
      break;
    case Icon::Globe:
      pen.ellipse(24, 24, 18, 18);
      pen.ellipse(24, 24, 8, 18);
      pen.line(6, 24, 42, 24);
      break;
    case Icon::Plus:
      pen.line(24, 8, 24, 40);
      pen.line(8, 24, 40, 24);
      break;
    case Icon::Tasks: {
      pen.rect(6, 6, 42, 42);
      const double tick[3][2] = {{14, 25}, {21, 32}, {34, 16}};
      pen.polyline(tick, 3, false);
      break;
    }
    case Icon::Expenses: {
      // A wallet: the body, its flap line and the clasp.
      pen.rect(5, 12, 43, 40);
      pen.line(5, 20, 43, 20);
      pen.line(31, 30, 37, 30);
      break;
    }
    case Icon::Handheld:
      pen.rect(13, 3, 35, 45);
      pen.line(21, 38, 27, 38);
      break;
    case Icon::Plugins: {
      // Lucide "blocks" at twice its grid, stroked so it also draws white on a selected tile.
      pen.rect(28, 6, 42, 20);
      const double blocks[7][2] = {{20, 42}, {20, 14}, {6, 14}, {6, 42}, {34, 42}, {34, 28}, {6, 28}};
      pen.polyline(blocks, 7, false);
      break;
    }
    case Icon::Play: {
      const double play[3][2] = {{12, 6}, {40, 24}, {12, 42}};
      pen.polyline(play, 3, true);
      break;
    }
    case Icon::Pause:
      pen.line(17, 8, 17, 40);
      pen.line(31, 8, 31, 40);
      break;
    case Icon::Home: {
      // Lucide "house" at twice its 24 px grid: roof and walls, then the door.
      const double house[5][2] = {{6, 20}, {24, 5}, {42, 20}, {42, 42}, {6, 42}};
      pen.polyline(house, 5, true);
      const double door[4][2] = {{18, 42}, {18, 27}, {30, 27}, {30, 42}};
      pen.polyline(door, 4, false);
      break;
    }
  }
}

}  // namespace flyleafhome
