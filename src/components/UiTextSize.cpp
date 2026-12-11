#include "components/UiTextSize.h"

#include <EpdFont.h>
#include <EpdFontFamily.h>
#include <FontCacheManager.h>
#include <GfxRenderer.h>
#include <Logging.h>
#include <builtinFonts/ubuntu_10_bold.h>
#include <builtinFonts/ubuntu_10_regular.h>
#include <builtinFonts/ubuntu_11_bold.h>
#include <builtinFonts/ubuntu_11_regular.h>
#include <builtinFonts/ubuntu_12_bold.h>
#include <builtinFonts/ubuntu_12_regular.h>
#include <builtinFonts/ubuntu_14_bold.h>
#include <builtinFonts/ubuntu_14_regular.h>
#include <builtinFonts/ubuntu_7_regular.h>
#include <builtinFonts/ubuntu_8_regular.h>
#include <builtinFonts/ubuntu_9_bold.h>
#include <builtinFonts/ubuntu_9_regular.h>

#include "CrossPointSettings.h"
#include "fontIds.h"

namespace uitextsize {
namespace {

// Flash-resident faces; EpdFontFamily holds pointers to these.
EpdFont ubuntu7Regular(&ubuntu_7_regular);
EpdFont ubuntu8Regular(&ubuntu_8_regular);
EpdFont ubuntu9Regular(&ubuntu_9_regular);
EpdFont ubuntu9Bold(&ubuntu_9_bold);
EpdFont ubuntu10Regular(&ubuntu_10_regular);
EpdFont ubuntu10Bold(&ubuntu_10_bold);
EpdFont ubuntu11Regular(&ubuntu_11_regular);
EpdFont ubuntu11Bold(&ubuntu_11_bold);
EpdFont ubuntu12Regular(&ubuntu_12_regular);
EpdFont ubuntu12Bold(&ubuntu_12_bold);
EpdFont ubuntu14Regular(&ubuntu_14_regular);
EpdFont ubuntu14Bold(&ubuntu_14_bold);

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
     EpdFontFamily(7, &ubuntu7Regular),
     EpdFontFamily(9, &ubuntu9Regular, &ubuntu9Bold),
     EpdFontFamily(11, &ubuntu11Regular, &ubuntu11Bold)},
    {{8, 10, 12},
     EpdFontFamily(8, &ubuntu8Regular),
     EpdFontFamily(10, &ubuntu10Regular, &ubuntu10Bold),
     EpdFontFamily(12, &ubuntu12Regular, &ubuntu12Bold)},
    {{10, 12, 14},
     EpdFontFamily(10, &ubuntu10Regular, &ubuntu10Bold),
     EpdFontFamily(12, &ubuntu12Regular, &ubuntu12Bold),
     EpdFontFamily(14, &ubuntu14Regular, &ubuntu14Bold)},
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
