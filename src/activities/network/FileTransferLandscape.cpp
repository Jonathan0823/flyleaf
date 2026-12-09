#include "FileTransferLandscape.h"

#include <GfxRenderer.h>
#include <I18n.h>

#include <algorithm>
#include <cstdio>

#include "FileTransferLayout.h"
#include "components/UITheme.h"
#include "fontIds.h"
#include "util/QrUtils.h"

namespace {
constexpr int QR_MAX_EDGE = 198;  // same edge as the portrait layout
// Hotspot caption rows under the right QR: the URL, the fallback URL, then the Tasks and Expenses pages (the small
// lines are shorter than a UI_10 line, so four UI_10 lines is a safe reserve).
constexpr int kHotspotCaptionLines = 4;

void drawFitted(const GfxRenderer& renderer, const int fontId, const filetransferlayout::Box& box, const char* text,
                const bool bold) {
  if (box.w <= 0 || text == nullptr || text[0] == '\0') return;
  const auto style = bold ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR;
  const std::string fitted = renderer.truncatedText(fontId, text, box.w, style);
  renderer.drawText(fontId, box.x, box.y, fitted.c_str(), true, style);
}

// Views are not null-terminated: copy into a bounded, terminated buffer for the C-string APIs.
void terminated(char* buf, const size_t size, const std::string_view text) {
  snprintf(buf, size, "%.*s", static_cast<int>(std::min(text.size(), size - 1)), text.data());
}

// The other pages the web server serves, one small line each under `after`.
void drawPages(const GfxRenderer& renderer, const FileTransferLandscapeView& view, filetransferlayout::Box after,
               const int smallHeight) {
  char tasks[96];
  char expenses[96];
  terminated(tasks, sizeof(tasks), view.tasksUrl);
  terminated(expenses, sizeof(expenses), view.expensesUrl);
  after.y += smallHeight;
  drawFitted(renderer, SMALL_FONT_ID, after, tasks, false);
  after.y += smallHeight;
  drawFitted(renderer, SMALL_FONT_ID, after, expenses, false);
}

// Hotspot mode: join the hotspot on the left, open the page on the right. Split from the caller to keep each
// function's locals under the stack budget.
void drawHotspotColumns(GfxRenderer& renderer, const FileTransferLandscapeView& view,
                        const filetransferlayout::LandscapeLayout& layout, const int lineHeight, const char* primary,
                        const char* secondary) {
  char ssid[40];
  terminated(ssid, sizeof(ssid), view.ssid);
  char wifiPayload[64];
  snprintf(wifiPayload, sizeof(wifiPayload), "WIFI:T:nopass;S:%s;;", ssid);
  const char* headings[2] = {tr(STR_CONNECT_WIFI_HINT), tr(STR_OPEN_URL_HINT)};
  const char* payloads[2] = {wifiPayload, primary};
  for (int i = 0; i < 2; i++) {
    const auto& column = layout.columns[i];
    drawFitted(renderer, UI_10_FONT_ID, column.heading, headings[i], true);
    QrUtils::drawQrCode(renderer, Rect{column.qr.x, column.qr.y, column.qr.w, column.qr.h}, payloads[i]);

    filetransferlayout::Box line = column.caption;
    line.h = lineHeight;
    drawFitted(renderer, UI_10_FONT_ID, line, i == 0 ? ssid : primary, false);
    if (i == 1) {
      line.y += lineHeight;
      drawFitted(renderer, SMALL_FONT_ID, line, secondary, false);
      drawPages(renderer, view, line, renderer.getLineHeight(SMALL_FONT_ID));
    }
  }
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
                                                          lineHeight, QR_MAX_EDGE, kHotspotCaptionLines);

  char primary[96];
  char secondary[96];
  terminated(primary, sizeof(primary), view.primaryUrl);
  terminated(secondary, sizeof(secondary), view.secondaryUrl);

  if (!view.apMode) {
    const auto& qr = layout.columns[0].qr;
    QrUtils::drawQrCode(renderer, Rect{qr.x, qr.y, qr.w, qr.h}, primary);

    filetransferlayout::Box line = layout.textColumn;
    line.h = lineHeight;
    drawFitted(renderer, UI_10_FONT_ID, line, tr(STR_OPEN_URL_HINT), true);
    line.y += lineHeight;
    drawFitted(renderer, UI_10_FONT_ID, line, tr(STR_SCAN_QR_HINT), true);
    line.y += lineHeight + metrics.verticalSpacing * 2;
    drawFitted(renderer, UI_10_FONT_ID, line, primary, true);
    line.y += lineHeight + 5;
    drawFitted(renderer, SMALL_FONT_ID, line, secondary, false);
    drawPages(renderer, view, line, renderer.getLineHeight(SMALL_FONT_ID));
    return;
  }

  drawHotspotColumns(renderer, view, layout, lineHeight, primary, secondary);
}
