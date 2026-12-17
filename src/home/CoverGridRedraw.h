#pragma once

// When the cover grid Home must draw again after its covers were loaded. Home draws once per visit, so a redraw is
// only for a change the first draw could not show. No firmware headers.
namespace homemodel {

// A grid book's cover changed if the loading popup appeared (a thumbnail was made, or tried) or whether the book has a
// cover path flipped (a thumbnail on disk filled one in, or a failure cleared it).
constexpr bool gridCoverChanged(const bool hadPath, const bool hasPath, const bool showedLoading) {
  return showedLoading || hadPath != hasPath;
}

constexpr bool gridNeedsRedraw(const bool anyCoverChanged, const bool slotHeightChanged) {
  return anyCoverChanged || slotHeightChanged;
}

}  // namespace homemodel
