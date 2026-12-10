#include "FlyleafTheme.h"

#include <GfxRenderer.h>

#include <string>

#include "FlyleafHeader.h"
#include "components/UITheme.h"
#include "fontIds.h"

// Desk header with a clock: the SDK header anchors the right label to the (clock-limited) title area, which
// would put it left of the centred clock. Draw the title row without the label, then place the label between the
// clock and the battery, clipped with an ellipsis. Everything else defers to the shared header.
void FlyleafTheme::drawHeader(const GfxRenderer& renderer, Rect rect, const char* title, const char* subtitle,
                              const bool backButton) const {
  namespace fui = freeink::ui;
  const ThemeMetrics& metrics = UITheme::getInstance().getMetrics();
  if (!metrics.headerSingleRow || subtitle == nullptr || subtitle[0] == '\0') {
    LyraTheme::drawHeader(renderer, rect, title, subtitle, backButton);
    return;
  }

  fui::HeaderProps props;
  applyHeaderStatus(renderer, props);
  if (props.status.clockText == nullptr) {
    // No clock: the shared header already clips title against the label.
    LyraTheme::drawHeader(renderer, rect, title, subtitle, backButton);
    return;
  }

  LyraTheme::drawHeader(renderer, rect, title, nullptr, backButton);

  const fui::Rect band = headerBand(renderer,
                                    fui::Rect{static_cast<int16_t>(rect.x), static_cast<int16_t>(rect.y),
                                              static_cast<int16_t>(rect.width), static_cast<int16_t>(rect.height)},
                                    props);
  const auto& battery = props.status.battery;
  const EpdFontFamily::Style statusStyle = battery.text.bold ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR;
  const int labelWidth = battery.label ? renderer.getTextWidth(SMALL_FONT_ID, battery.label, statusStyle) : -1;
  const int batteryWidth = FlyleafHeader::batteryReserve(battery.glyphWidth, labelWidth, battery.gap);
  const int clockWidth = renderer.getTextWidth(SMALL_FONT_ID, props.status.clockText, statusStyle);
  const FlyleafHeader::LabelZone zone =
      FlyleafHeader::labelZone(band.x, band.width, props.status.edgeInset, batteryWidth, clockWidth);
  if (zone.width <= 0) return;

  const std::string clipped = renderer.truncatedText(SMALL_FONT_ID, subtitle, zone.width, EpdFontFamily::REGULAR);
  const int width = renderer.getTextWidth(SMALL_FONT_ID, clipped.c_str());
  const int y = band.y + (band.height - renderer.getLineHeight(SMALL_FONT_ID)) / 2;
  renderer.drawText(SMALL_FONT_ID, zone.right - width, y, clipped.c_str());
}
