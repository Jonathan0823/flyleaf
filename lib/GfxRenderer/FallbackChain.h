#pragma once

#include <cstddef>
#include <cstdint>

// Pure fallback-chain resolution for GfxRenderer::resolveTextFontId. A primary font id has an ordered
// chain of fallback ids (script fallback first, e.g. the built-in interface face; reader-font CJK
// fallback second). A string is routed, as a unit, to the first chain entry that covers the first
// codepoint the primary lacks.
namespace fallbackchain {

inline constexpr int kNone = 0;  // font id 0 is the "not found" sentinel

// covers(id, cp): whether the font registered under id can draw cp. Entries equal to kNone are skipped.
// Returns the first chain entry covering cp, or kNone.
template <typename Covers>
inline int pick(const int* chain, const size_t count, const uint32_t cp, Covers covers) {
  for (size_t i = 0; i < count; ++i) {
    if (chain[i] != kNone && covers(chain[i], cp)) return chain[i];
  }
  return kNone;
}

}  // namespace fallbackchain
