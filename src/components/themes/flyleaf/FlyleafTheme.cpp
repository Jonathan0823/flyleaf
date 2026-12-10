#include "FlyleafTheme.h"

#include <GfxRenderer.h>
#include <HalGPIO.h>

#include "components/FlyleafStyle.h"
#include "fontIds.h"

// Button hints: the positions, sizes and labels are Lyra's (they mark the physical buttons); only the outline changes
// to the Home button shape (2 px, radius 10).
namespace {
constexpr int kRadius = flyleafstyle::kButtonRadius;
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
