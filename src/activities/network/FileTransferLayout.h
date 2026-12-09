#pragma once

#include <algorithm>

// Pure geometry for the File Transfer screen on a wide (landscape) viewport. The portrait layout
// stacks everything down the screen; at 800x480 that runs off the bottom, so landscape puts the
// QR codes side by side instead. No firmware headers, so the host tests cover it.
namespace filetransferlayout {

struct Box {
  int x = 0;
  int y = 0;
  int w = 0;
  int h = 0;
};

struct Column {
  Box heading;  // bold caption above the QR (access point mode only)
  Box qr;
  Box caption;  // text under the QR (access point mode only)
};

struct LandscapeLayout {
  // Station mode: columns[0].qr on the left, textColumn on the right.
  // Access point mode: two columns, each with heading, QR and caption.
  Column columns[2];
  Box textColumn;
};

// top/bottom bound the free band under the sub header; width is the full viewport width.
// maxQr is the largest QR edge the portrait layout uses.
inline LandscapeLayout landscapeLayout(const bool apMode, const int width, const int top, const int bottom,
                                       const int pad, const int gap, const int lineHeight, const int maxQr,
                                       const int captionLines = 2) {
  LandscapeLayout layout;
  const int half = width / 2;
  if (!apMode) {
    const int qr = std::max(0, std::min({maxQr, bottom - top, half - 2 * pad}));
    layout.columns[0].qr = Box{(half - qr) / 2, top + (bottom - top - qr) / 2, qr, qr};
    layout.textColumn = Box{half, layout.columns[0].qr.y, std::max(0, half - pad), qr};
    return layout;
  }
  const int headingBottom = top + lineHeight + gap;
  const int captionHeight = captionLines * lineHeight;  // the caller's caption rows, each at most lineHeight
  const int qr = std::max(0, std::min({maxQr, bottom - headingBottom - gap - captionHeight, half - 2 * pad}));
  for (int i = 0; i < 2; i++) {
    const int x0 = i * half;
    Column& column = layout.columns[i];
    column.heading = Box{x0 + pad, top, std::max(0, half - 2 * pad), lineHeight};
    column.qr = Box{x0 + (half - qr) / 2, headingBottom, qr, qr};
    const int captionY = headingBottom + qr + gap;
    column.caption = Box{x0 + pad, captionY, std::max(0, half - 2 * pad), std::max(0, bottom - captionY)};
  }
  return layout;
}

}  // namespace filetransferlayout
