#include "components/UiTextSize.h"

#include <EpdFont.h>
#include <EpdFontFamily.h>
#include <FontCacheManager.h>
#include <GfxRenderer.h>
#include <Logging.h>
#include <VectorFontSupport.h>
#include <builtinFonts/notoui_10_bold.h>
#include <builtinFonts/notoui_10_regular.h>
#include <builtinFonts/notoui_12_bold.h>
#include <builtinFonts/notoui_12_regular.h>
#include <builtinFonts/notoui_8_regular.h>

#include "CrossPointSettings.h"
#include "components/UiFontPlan.h"
#include "fontIds.h"

namespace uitextsize {
namespace {

// Flash-resident faces; EpdFontFamily holds pointers to these.
EpdFont noto8Regular(&notoui_8_regular);
EpdFont noto10Regular(&notoui_10_regular);
EpdFont noto10Bold(&notoui_10_bold);
EpdFont noto12Regular(&notoui_12_regular);
EpdFont noto12Bold(&notoui_12_bold);

// Only the Normal tier is built in (see uifont::plan for when other sizes apply).
const EpdFontFamily kSmall(8, &noto8Regular);
const EpdFontFamily kBody(10, &noto10Regular, &noto10Bold);
const EpdFontFamily kTitle(12, &noto12Regular, &noto12Bold);

bool applied = false;
bool ttfPresent = false;  // the stored family is a vector family on the card (InterfaceFont.cpp)
bool ttfLoaded = false;   // and its faces are registered

// Interface font source: the stored family counts once its faces are loaded.
uifont::Plan currentPlan() {
#if CROSSPOINT_VECTOR_FONTS
  constexpr bool kVector = true;
#else
  constexpr bool kVector = false;
#endif
  const bool chosen = SETTINGS.interfaceFontName[0] != '\0';
  return uifont::plan({kVector, chosen, ttfPresent, ttfLoaded, SETTINGS.uiTextSize});
}

}  // namespace

PointSizes current() {
  return currentPlan().sizes;
}

bool textSizeRowVisible() { return currentPlan().showTextSizeRow; }

void setBuiltInScriptFallbacks(GfxRenderer& renderer) {
  renderer.setScriptFallbackFont(SMALL_FONT_ID, kBuiltInSmallFontId);
  renderer.setScriptFallbackFont(UI_10_FONT_ID, kBuiltInBodyFontId);
  renderer.setScriptFallbackFont(UI_12_FONT_ID, kBuiltInTitleFontId);
}

void clearBuiltInScriptFallbacks(GfxRenderer& renderer) {
  renderer.clearScriptFallbackFont(SMALL_FONT_ID);
  renderer.clearScriptFallbackFont(UI_10_FONT_ID);
  renderer.clearScriptFallbackFont(UI_12_FONT_ID);
}

void setInterfaceFontState(bool present, bool loaded) {
  ttfPresent = present;
  ttfLoaded = loaded;
}

void apply(GfxRenderer& renderer) {
  if (applied) return;
  registerBuiltIn(renderer);
}

void registerBuiltIn(GfxRenderer& renderer) {
  renderer.removeFont(SMALL_FONT_ID);
  renderer.removeFont(UI_10_FONT_ID);
  renderer.removeFont(UI_12_FONT_ID);
  renderer.insertFont(SMALL_FONT_ID, kSmall);
  renderer.insertFont(UI_10_FONT_ID, kBody);
  renderer.insertFont(UI_12_FONT_ID, kTitle);
  // The same faces again under their own ids (script fallbacks of a TTF interface font).
  for (const int id : {kBuiltInSmallFontId, kBuiltInBodyFontId, kBuiltInTitleFontId}) renderer.removeFont(id);
  renderer.insertFont(kBuiltInSmallFontId, kSmall);
  renderer.insertFont(kBuiltInBodyFontId, kBody);
  renderer.insertFont(kBuiltInTitleFontId, kTitle);
  clearBuiltInScriptFallbacks(renderer);
  if (auto* cache = renderer.getFontCacheManager()) cache->clearCache();
  applied = true;
  LOG_DBG("UITXT", "Interface fonts: built-in Normal 8/10/12 pt");
}

}  // namespace uitextsize
