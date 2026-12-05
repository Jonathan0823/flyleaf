#include "FileTransferLandscape.h"

#include <GfxRenderer.h>
#include <I18n.h>

#include "FileTransferLayout.h"
#include "components/UITheme.h"
#include "fontIds.h"
#include "util/QrUtils.h"

namespace {
constexpr int QR_MAX_EDGE = 198;  // same edge as the portrait layout

void drawFitted(GfxRenderer& renderer, const int fontId, const filetransferlayout::Box& box, const char* text,
                const bool bold) {
  if (box.w <= 0 || text == nullptr || text[0] == '\0') return;
  const auto style = bold ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR;
  const std::string fitted = renderer.truncatedText(fontId, text, box.w, style);
  renderer.drawText(fontId, box.x, box.y, fitted.c_str(), true, style);
}
}  // namespace

void drawFileTransferLandscape(GfxRenderer& renderer, const FileTransferLandscapeView& view) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const Rect safe = UITheme::getInstance().getScreenSafeArea(renderer, true, false);
  const int lineHeight = renderer.getLineHeight(UI_10_FONT_ID);
  const int top = metrics.topPadding + metrics.headerHeight + metrics.tabBarHeight + metrics.verticalSpacing;
  const int bottom = safe.y + safe.height;
  const auto layout = filetransferlayout::landscapeLayout(view.apMode, renderer.getScreenWidth(), top, bottom,
                                                          metrics.contentSidePadding, metrics.verticalSpacing,
                                                          lineHeight, QR_MAX_EDGE);

  if (!view.apMode) {
    const auto& qr = layout.columns[0].qr;
    QrUtils::drawQrCode(renderer, Rect{qr.x, qr.y, qr.w, qr.h}, view.primaryUrl);

    filetransferlayout::Box line = layout.textColumn;
    line.h = lineHeight;
    drawFitted(renderer, UI_10_FONT_ID, line, tr(STR_OPEN_URL_HINT), true);
    line.y += lineHeight;
    drawFitted(renderer, UI_10_FONT_ID, line, tr(STR_SCAN_QR_HINT), true);
    line.y += lineHeight + metrics.verticalSpacing * 2;
    drawFitted(renderer, UI_10_FONT_ID, line, view.primaryUrl.c_str(), true);
    line.y += lineHeight + 5;
    drawFitted(renderer, SMALL_FONT_ID, line, view.secondaryUrl.c_str(), false);
    return;
  }

  // Left: join the hotspot. Right: open the page.
  const std::string wifiPayload = std::string("WIFI:T:nopass;S:") + view.ssid + ";;";
  const char* headings[2] = {tr(STR_CONNECT_WIFI_HINT), tr(STR_OPEN_URL_HINT)};
  const std::string* payloads[2] = {&wifiPayload, &view.primaryUrl};
  for (int i = 0; i < 2; i++) {
    const auto& column = layout.columns[i];
    drawFitted(renderer, UI_10_FONT_ID, column.heading, headings[i], true);
    QrUtils::drawQrCode(renderer, Rect{column.qr.x, column.qr.y, column.qr.w, column.qr.h}, *payloads[i]);

    filetransferlayout::Box line = column.caption;
    line.h = lineHeight;
    drawFitted(renderer, UI_10_FONT_ID, line, i == 0 ? view.ssid.c_str() : view.primaryUrl.c_str(), false);
    if (i == 1) {
      line.y += lineHeight;
      drawFitted(renderer, SMALL_FONT_ID, line, view.secondaryUrl.c_str(), false);
    }
  }
}
