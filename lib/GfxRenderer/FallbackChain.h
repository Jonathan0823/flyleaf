#pragma once

#include <cstddef>
#include <cstdint>

// Pure fallback-chain resolution for GfxRenderer::resolveTextFontId. A primary font id has an ordered
// chain of fallback ids (script fallback first, e.g. the built-in interface face; reader-font CJK
// fallback second). A string is routed, as a unit, to one face: see StringPick.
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

// Whole-string routing (drawText draws a call in one face). Feed every non-ASCII codepoint the string draws,
// then result(): the primary when it covers them all; else the first chain entry that covers them all, the
// primary's codepoints included, so the switch drops none; else the entry covering the first codepoint the
// primary lacks (best effort: some glyph misses either way). covers(id, cp) must answer for the primary too.
class StringPick {
 public:
  static constexpr size_t kMaxChain = 2;

  StringPick(const int primary, const int* chain, const size_t count)
      : primary_(primary), chain_(chain), count_(count < kMaxChain ? count : kMaxChain) {
    for (size_t i = 0; i < count_; ++i) coversAll_[i] = chain_[i] != kNone;
  }

  template <typename Covers>
  void add(const uint32_t cp, Covers covers) {
    if (!covers(primary_, cp)) {
      if (primaryAll_) firstMiss_ = pick(chain_, count_, cp, covers);
      primaryAll_ = false;
    }
    for (size_t i = 0; i < count_; ++i) {
      if (coversAll_[i] && !covers(chain_[i], cp)) coversAll_[i] = false;
    }
  }

  // Nothing more can change result(): the primary missed and no chain entry still covers everything.
  bool settled() const {
    if (primaryAll_) return false;
    for (size_t i = 0; i < count_; ++i) {
      if (coversAll_[i]) return false;
    }
    return true;
  }

  int result() const {
    if (primaryAll_) return primary_;
    for (size_t i = 0; i < count_; ++i) {
      if (coversAll_[i]) return chain_[i];
    }
    return firstMiss_ == kNone ? primary_ : firstMiss_;
  }

 private:
  int primary_;
  const int* chain_;
  size_t count_;
  bool primaryAll_ = true;
  bool coversAll_[kMaxChain] = {false, false};
  int firstMiss_ = kNone;
};

}  // namespace fallbackchain
