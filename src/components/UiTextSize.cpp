#include "components/UiTextSize.h"

#include <EpdFont.h>
#include <EpdFontFamily.h>
#include <FontCacheManager.h>
#include <GfxRenderer.h>
#include <Logging.h>
#include <builtinFonts/notoui_10_bold.h>
#include <builtinFonts/notoui_10_regular.h>
#include <builtinFonts/notoui_11_bold.h>
#include <builtinFonts/notoui_11_regular.h>
#include <builtinFonts/notoui_12_bold.h>
#include <builtinFonts/notoui_12_regular.h>
#include <builtinFonts/notoui_14_bold.h>
#include <builtinFonts/notoui_14_regular.h>
#include <builtinFonts/notoui_7_regular.h>
#include <builtinFonts/notoui_8_regular.h>
#include <builtinFonts/notoui_9_bold.h>
#include <builtinFonts/notoui_9_regular.h>

#include "CrossPointSettings.h"
#include "fontIds.h"

namespace uitextsize {
namespace {

// Flash-resident faces; EpdFontFamily holds pointers to these.
EpdFont noto7Regular(&notoui_7_regular);
EpdFont noto8Regular(&notoui_8_regular);
EpdFont noto9Regular(&notoui_9_regular);
EpdFont noto9Bold(&notoui_9_bold);
EpdFont noto10Regular(&notoui_10_regular);
EpdFont noto10Bold(&notoui_10_bold);
EpdFont noto11Regular(&notoui_11_regular);
EpdFont noto11Bold(&notoui_11_bold);
EpdFont noto12Regular(&notoui_12_regular);
EpdFont noto12Bold(&notoui_12_bold);
EpdFont noto14Regular(&notoui_14_regular);
EpdFont noto14Bold(&notoui_14_bold);

struct Tier {
  PointSizes sizes;
  EpdFontFamily small;
  EpdFontFamily body;
  EpdFontFamily title;
};

// Indexed by CrossPointSettings::UI_TEXT_SIZE. The small slot of the Small and
// Normal tiers is regular-only, as before; Large reuses the 10 pt pair.
const Tier kTiers[] = {
    {{7, 9, 11},
     EpdFontFamily(7, &noto7Regular),
     EpdFontFamily(9, &noto9Regular, &noto9Bold),
     EpdFontFamily(11, &noto11Regular, &noto11Bold)},
    {{8, 10, 12},
     EpdFontFamily(8, &noto8Regular),
     EpdFontFamily(10, &noto10Regular, &noto10Bold),
     EpdFontFamily(12, &noto12Regular, &noto12Bold)},
    {{10, 12, 14},
     EpdFontFamily(10, &noto10Regular, &noto10Bold),
     EpdFontFamily(12, &noto12Regular, &noto12Bold),
     EpdFontFamily(14, &noto14Regular, &noto14Bold)},
};
constexpr int kTierCount = sizeof(kTiers) / sizeof(kTiers[0]);

int appliedTier = -1;

int currentTier() {
  const int tier = SETTINGS.uiTextSize;
  return tier < kTierCount ? tier : CrossPointSettings::UI_TEXT_NORMAL;
}

}  // namespace

PointSizes current() { return kTiers[currentTier()].sizes; }

void apply(GfxRenderer& renderer) {
  const int tier = currentTier();
  if (tier == appliedTier) return;
  const Tier& t = kTiers[tier];
  renderer.removeFont(SMALL_FONT_ID);
  renderer.removeFont(UI_10_FONT_ID);
  renderer.removeFont(UI_12_FONT_ID);
  renderer.insertFont(SMALL_FONT_ID, t.small);
  renderer.insertFont(UI_10_FONT_ID, t.body);
  renderer.insertFont(UI_12_FONT_ID, t.title);
  if (auto* cache = renderer.getFontCacheManager()) cache->clearCache();
  appliedTier = tier;
  LOG_DBG("UITXT", "Interface text size %d: %u/%u/%u pt", tier, t.sizes.small, t.sizes.body, t.sizes.title);
}

}  // namespace uitextsize
