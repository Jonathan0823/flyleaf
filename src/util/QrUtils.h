#pragma once

#include <GfxRenderer.h>

#include <string>

#include "components/themes/BaseTheme.h"

namespace QrUtils {

// Renders a QR code with the given text payload within the specified bounding box.
void drawQrCode(const GfxRenderer& renderer, const Rect& bounds, const std::string& textPayload);

// Same, for a null-terminated payload that is already within the QR capacity (no copy, no truncation).
void drawQrCode(const GfxRenderer& renderer, const Rect& bounds, const char* textPayload);

}  // namespace QrUtils
