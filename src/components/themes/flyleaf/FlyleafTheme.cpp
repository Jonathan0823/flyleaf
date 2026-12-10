#include "FlyleafTheme.h"

#include <GfxRenderer.h>
#include <HalGPIO.h>

#include <string>

#include <BoardConfig.h>

#include <algorithm>

#include "FlyleafHeader.h"
#include "components/FlyleafStyle.h"
#include "components/UIScale.h"
#include "components/UITheme.h"
#include "devicemode/DeviceModeUi.h"
#include "fontIds.h"

// Button hints: the positions, sizes and labels are Lyra's (they mark the physical buttons); only the outline changes
// to the Home button shape (2 px, radius 10).
namespace {
constexpr int kRadius = flyleafstyle::kSmallCardRadius;
constexpr int kLine = flyleafstyle::kOutline;
constexpr int topHintButtonY = 345;  // X4 stacked side buttons, as Lyra
}  // namespace

void FlyleafTheme::drawButtonHints(GfxRenderer& renderer, const char* btn1, const char* btn2, const char* btn3,
                                   const char* btn4) const {
  if (gpio.hasTouch()) {
    return;
  }

  const GfxRenderer::Orientation orig_orientation = renderer.getOrientation();
  renderer.setOrientation(GfxRenderer::Orientation::Portrait);

  const int pageHeight = renderer.getScreenHeight();
  constexpr int buttonWidth = 80;
  constexpr int smallButtonHeight = 15;
  constexpr int buttonHeight = FlyleafMetrics::values.buttonHintsHeight;
  constexpr int buttonY = FlyleafMetrics::values.buttonHintsHeight;  // Distance from bottom
  // Same positions as Lyra: the 528-wide X3 gets more spacing than the 480-wide boards.
  constexpr int narrowButtonPositions[] = {58, 146, 254, 342};
  constexpr int wideButtonPositions[] = {65, 157, 291, 383};
  const int* buttonPositions = renderer.getScreenWidth() >= 528 ? wideButtonPositions : narrowButtonPositions;
  const char* labels[] = {btn1, btn2, btn3, btn4};
  const bool grayscale = renderer.getRenderMode() != GfxRenderer::BW && !renderer.grayPlanesAreAbsolute();

  for (int i = 0; i < 4; i++) {
    const int x = buttonPositions[i];
    if (labels[i] != nullptr && labels[i][0] != '\0') {
      renderer.fillRoundedRect(x, pageHeight - buttonY, buttonWidth, buttonHeight, kRadius,
                               grayscale ? Color::Black : Color::White);
      if (grayscale) continue;
      renderer.drawRoundedRect(x, pageHeight - buttonY, buttonWidth, buttonHeight, kLine, kRadius, true, true, false,
                               false, true);
      drawHintLabel(renderer, SMALL_FONT_ID, labels[i], x, buttonWidth, pageHeight - buttonY, buttonHeight);
    } else {
      renderer.fillRoundedRect(x, pageHeight - smallButtonHeight, buttonWidth, smallButtonHeight, kRadius,
                               grayscale ? Color::Black : Color::White);
      if (grayscale) continue;
      renderer.drawRoundedRect(x, pageHeight - smallButtonHeight, buttonWidth, smallButtonHeight, kLine, kRadius, true,
                               true, false, false, true);
    }
  }

  renderer.setOrientation(orig_orientation);
}

void FlyleafTheme::drawSideButtonHints(const GfxRenderer& renderer, const char* topBtn, const char* bottomBtn) const {
  if (gpio.hasTouch()) {
    return;
  }

  const int screenWidth = renderer.getScreenWidth();
  constexpr int buttonWidth = FlyleafMetrics::values.sideButtonHintsWidth;
  constexpr int buttonHeight = 78;

  const auto has = [](const char* s) { return s != nullptr && s[0] != '\0'; };

  if (gpio.hasEdgeSideButtons()) {
    // Edge-button layout (X3, X4 Pro): Up on the left edge, Down on the right edge, positioned higher.
    constexpr int x3ButtonY = 155;

    if (has(topBtn)) {
      renderer.drawRoundedRect(0, x3ButtonY, buttonWidth, buttonHeight, kLine, kRadius, false, true, false, true, true);
      const int textWidth = renderer.getTextWidth(SMALL_FONT_ID, topBtn);
      renderer.drawTextRotated90CW(SMALL_FONT_ID, 0, x3ButtonY + (buttonHeight + textWidth) / 2, topBtn);
    }

    if (has(bottomBtn)) {
      const int rightX = screenWidth - buttonWidth;
      renderer.drawRoundedRect(rightX, x3ButtonY, buttonWidth, buttonHeight, kLine, kRadius, true, false, true, false,
                               true);
      const int textWidth = renderer.getTextWidth(SMALL_FONT_ID, bottomBtn);
      renderer.drawTextRotated90CW(SMALL_FONT_ID, rightX, x3ButtonY + (buttonHeight + textWidth) / 2, bottomBtn);
    }
  } else {
    // X4 layout: both buttons stacked on the right side.
    const char* labels[] = {topBtn, bottomBtn};
    const int x = screenWidth - buttonWidth;

    if (has(topBtn)) {
      renderer.drawRoundedRect(x, topHintButtonY, buttonWidth, buttonHeight, kLine, kRadius, true, false, true, false,
                               true);
    }
    if (has(bottomBtn)) {
      renderer.drawRoundedRect(x, topHintButtonY + buttonHeight + 5, buttonWidth, buttonHeight, kLine, kRadius, true,
                               false, true, false, true);
    }

    for (int i = 0; i < 2; i++) {
      if (has(labels[i])) {
        const int y = topHintButtonY + (i * buttonHeight) + 5;
        const int textWidth = renderer.getTextWidth(SMALL_FONT_ID, labels[i]);
        renderer.drawTextRotated90CW(SMALL_FONT_ID, x, y + (buttonHeight + textWidth) / 2, labels[i]);
      }
    }
  }
}

// Desk header: one row. The whole band is the status strip, so the battery and the centred clock sit on the row's
// midline with the title, and the back button centres in the row (its box stays above the 40 px touch minimum).
void FlyleafTheme::applyHeaderStatus(const GfxRenderer& renderer, freeink::ui::HeaderProps& props) const {
  LyraTheme::applyHeaderStatus(renderer, props);
  if (!devicemodeui::isLandscape(renderer)) return;

  const int16_t row = static_cast<int16_t>(UITheme::getInstance().getMetrics().headerHeight -
                                           BoardConfig::ACTIVE.headerOffsetY);
  const int16_t buttonSize = std::min<int16_t>(FlyleafHeader::kSlimButton, static_cast<int16_t>(row - 8));
  const int titleFontId = uiScaleSpec().titleFontId;
  const int16_t opticalDrop =
      static_cast<int16_t>((renderer.getLineHeight(titleFontId) - renderer.getTextHeight(titleFontId)) / 2);
  props.leadingSize = buttonSize;
  props.trailingSize = buttonSize;
  props.actionOffsetY = static_cast<int16_t>((row - buttonSize) / 2 - 4 + opticalDrop);
  props.titleOffsetY = 0;
  props.status.stripHeight = row;
  props.status.clockCentered = true;
  props.status.battery.text.bold = true;  // the clock shares this style
}

// Lyra's sub-header on Flyleaf's content margin, so it lines up with the list rows.
void FlyleafTheme::drawSubHeader(const GfxRenderer& renderer, Rect rect, const char* label,
                                 const char* rightLabel) const {
  constexpr int padding = FlyleafMetrics::values.contentSidePadding;
  constexpr int labelGap = 8;
  const int contentWidth = std::max(0, rect.width - padding * 2);

  int labelWidth = contentWidth;
  if (rightLabel) {
    const auto clippedRight = renderer.truncatedText(SMALL_FONT_ID, rightLabel, contentWidth, EpdFontFamily::REGULAR);
    const int rightWidth = renderer.getTextWidth(SMALL_FONT_ID, clippedRight.c_str());
    renderer.drawText(SMALL_FONT_ID, rect.x + rect.width - padding - rightWidth, rect.y + 7, clippedRight.c_str());
    labelWidth = std::max(0, contentWidth - rightWidth - labelGap);
  }
  if (labelWidth > 0) {
    const auto clipped = renderer.truncatedText(UI_10_FONT_ID, label, labelWidth, EpdFontFamily::REGULAR);
    renderer.drawText(UI_10_FONT_ID, rect.x + padding, rect.y + 6, clipped.c_str(), true, EpdFontFamily::REGULAR);
  }
  renderer.drawLine(rect.x, rect.y + rect.height - 1, rect.x + rect.width - 1, rect.y + rect.height - 1, true);
}

// Desk header with a clock: the SDK header anchors the right label to the (clock-limited) title area, which
// would put it left of the centred clock. Draw the title row without the label, then place the label between the
// clock and the battery, clipped with an ellipsis. Everything else defers to the shared header.
void FlyleafTheme::drawHeader(const GfxRenderer& renderer, Rect rect, const char* title, const char* subtitle,
                              const bool backButton) const {
  namespace fui = freeink::ui;
  if (!devicemodeui::isLandscape(renderer) || subtitle == nullptr || subtitle[0] == '\0') {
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
