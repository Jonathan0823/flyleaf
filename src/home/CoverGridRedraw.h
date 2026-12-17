#pragma once

// Whether a cover grid book's cover changed while Home loaded its covers. No firmware headers.
namespace homemodel {

// True if the Loading popup appeared (a thumbnail was made or tried) or whether the book has a cover path flipped
// (a thumbnail on disk filled one in, or a failure cleared it).
constexpr bool gridCoverChanged(const bool hadPath, const bool hasPath, const bool showedLoading) {
  return showedLoading || hadPath != hasPath;
}

}  // namespace homemodel
