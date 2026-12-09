#pragma once

class GfxRenderer;

// Stroked line icons of the Flyleaf Home, drawn from the mockups' 48x48 design grid with the
// renderer's line primitives: orientation-independent, no bitmap flash, and exact to the SVGs.
namespace flyleafhome {

enum class Icon {
  Pomodoro,
  Library,
  Files,
  Connect,
  Settings,
  Desk,
  Globe,
  Plus,
  Plugins,
  Tasks,
  Expenses,
  Handheld,
  Play,
  Pause,
  Home
};

// (x, y) is the top-left of the 48x48 design box; scalePercent 100 is the design size.
// black=false draws white ink for icons on a black card.
void drawIcon(const GfxRenderer& renderer, Icon icon, int x, int y, bool black = true, int scalePercent = 100);

}  // namespace flyleafhome
