#pragma once

#include <cstdint>
#include <cstring>

// Pure planner for the interface font: where the interface text comes from, the point sizes of the
// three interface font ids (small, body, title) and whether the Interface Text Size row is shown.
// Built-in always gives the Normal tier (8/10/12 pt) with the row hidden; a vector (TTF/OTF) family
// from the SD card unlocks the stored tier. A stored tier is never rewritten by the plan.
namespace uifont {

enum class Source : uint8_t { BuiltIn, Ttf };

// Matches CrossPointSettings::UI_TEXT_SIZE.
inline constexpr uint8_t kTierSmall = 0;
inline constexpr uint8_t kTierNormal = 1;
inline constexpr uint8_t kTierLarge = 2;

struct PointSizes {
  uint8_t small;
  uint8_t body;
  uint8_t title;

  constexpr bool operator==(const PointSizes& o) const {
    return small == o.small && body == o.body && title == o.title;
  }
  constexpr bool operator!=(const PointSizes& o) const { return !(*this == o); }
};

struct Plan {
  Source source;
  PointSizes sizes;
  bool showTextSizeRow;
};

struct PlanInput {
  bool vectorFontsCompiledIn;  // CROSSPOINT_VECTOR_FONTS
  bool familyChosen;           // a vector family name is stored (empty name = Built-in)
  bool familyPresent;          // the chosen family is in the font registry
  bool familyLoaded;           // its faces loaded
  uint8_t storedTier;          // CrossPointSettings::uiTextSize
};

inline constexpr PointSizes tierSizes(uint8_t tier) {
  switch (tier) {
    case kTierSmall:
      return {7, 9, 11};
    case kTierLarge:
      return {10, 12, 14};
    default:  // Normal and out-of-range values
      return {8, 10, 12};
  }
}

// The interface borrows the reader's faces when both are the same, non-empty vector family.
inline bool sharesReaderFace(const char* interfaceFamily, const char* readerFamily) {
  return interfaceFamily && readerFamily && interfaceFamily[0] != '\0' &&
         std::strcmp(interfaceFamily, readerFamily) == 0;
}

// Whether the Interface Font row is listed (Settings and web GET). Needs a vector build, and either a
// vector family on the card to choose or a stored name (so a family missing from the card can be reset
// to Built-in).
inline constexpr bool interfaceFontRowVisible(bool vectorFontsCompiledIn, bool vectorFamilyOnCard, bool storedNameSet) {
  return vectorFontsCompiledIn && (vectorFamilyOnCard || storedNameSet);
}

inline constexpr Plan plan(const PlanInput& in) {
  const bool ttf = in.vectorFontsCompiledIn && in.familyChosen && in.familyPresent && in.familyLoaded;
  if (!ttf) return {Source::BuiltIn, tierSizes(kTierNormal), false};
  return {Source::Ttf, tierSizes(in.storedTier), true};
}

}  // namespace uifont
