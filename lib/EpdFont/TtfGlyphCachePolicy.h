#pragma once

// Pure retention policy for the TTF glyph caches (no allocation, no FreeType).
//
// The regular face at the reader size gets TWO tiers:
//   * core     - about 768 KB / 3072 glyphs; fills first, then becomes read-only and is never
//                flushed by normal rendering;
//   * overflow - the rest of the budget; cleared on its own when full.
// Bold / italic / bold-italic faces and other sizes get ONE small tier (64 KB / 512 glyphs, or the
// whole budget when it is smaller) that is flushed whole when full.
//
// The policy only decides where a glyph goes and when a tier is cleared; TtfEpdFont owns the
// buffers and applies each Decision. Single-tier caches always use Tier::Core.

#include <algorithm>
#include <cstddef>
#include <cstdint>

namespace ttfcache {

inline constexpr size_t kCoreBytes = 768 * 1024;
inline constexpr uint16_t kCoreGlyphs = 3072;
inline constexpr size_t kVariantBytes = 64 * 1024;
inline constexpr uint16_t kVariantGlyphs = 512;

enum class Tier : uint8_t { Core = 0, Overflow = 1 };

struct Budget {
  size_t coreBytes = 0;
  uint16_t coreGlyphs = 0;
  size_t overflowBytes = 0;  // 0 = single tier
  uint16_t overflowGlyphs = 0;
  bool twoTier() const { return overflowBytes > 0 && overflowGlyphs > 0; }
};

// regularFace: the regular style of a font loaded at the reader size (or any size's regular face).
// totalBytes / totalGlyphs: the whole budget handed to load().
inline Budget makeBudget(const bool regularFace, const size_t totalBytes, const uint16_t totalGlyphs) {
  Budget b;
  if (!regularFace) {
    b.coreBytes = std::min(totalBytes, kVariantBytes);
    b.coreGlyphs = std::min<uint16_t>(totalGlyphs, kVariantGlyphs);
    return b;
  }
  if (totalBytes > kCoreBytes && totalGlyphs > kCoreGlyphs) {
    b.coreBytes = kCoreBytes;
    b.coreGlyphs = kCoreGlyphs;
    b.overflowBytes = totalBytes - kCoreBytes;
    b.overflowGlyphs = static_cast<uint16_t>(totalGlyphs - kCoreGlyphs);
    return b;
  }
  b.coreBytes = totalBytes;
  b.coreGlyphs = totalGlyphs;
  return b;
}

struct Decision {
  Tier tier = Tier::Core;
  bool flush = false;     // clear that tier's contents before inserting
  bool sealCore = false;  // the core tier just became read-only
};

class RetentionPolicy {
 public:
  void configure(const Budget& budget) {
    budget_ = budget;
    clearAll();
  }

  // Size / family change: forget everything.
  void clearAll() {
    for (auto& t : tiers_) t = Counts{};
    coreSealed_ = false;
  }

  // Largest glyph bitmap any tier can hold; larger glyphs must be stored advance-only.
  size_t maxGlyphBytes() const {
    return budget_.twoTier() ? std::min(budget_.coreBytes, budget_.overflowBytes) : budget_.coreBytes;
  }

  // Where does a glyph of `bytes` go? Does not change state; call prepare() then record().
  Decision decide(const size_t bytes) const {
    Decision d;
    if (!budget_.twoTier()) {
      d.tier = Tier::Core;
      d.flush = !fits(Tier::Core, bytes);
      return d;
    }
    if (!coreSealed_ && fits(Tier::Core, bytes)) return d;
    d.sealCore = !coreSealed_;
    d.tier = Tier::Overflow;
    d.flush = !fits(Tier::Overflow, bytes);
    return d;
  }

  // Apply the Decision's side effects (seal / flush counters). The caller clears the matching buffers.
  void prepare(const Decision& d) {
    if (d.sealCore) coreSealed_ = true;
    if (d.flush) tiers_[idx(d.tier)] = Counts{};
  }

  // A glyph was stored in `tier`.
  void record(const Tier tier, const size_t bytes) {
    Counts& c = tiers_[idx(tier)];
    c.glyphs++;
    c.bytes += bytes;
  }

  bool coreSealed() const { return coreSealed_; }
  size_t usedBytes(const Tier t) const { return tiers_[idx(t)].bytes; }
  uint16_t glyphCount(const Tier t) const { return tiers_[idx(t)].glyphs; }
  const Budget& budget() const { return budget_; }

 private:
  struct Counts {
    size_t bytes = 0;
    uint16_t glyphs = 0;
  };
  static size_t idx(const Tier t) { return static_cast<size_t>(t); }

  bool fits(const Tier t, const size_t bytes) const {
    const bool core = (t == Tier::Core);
    const size_t capBytes = core ? budget_.coreBytes : budget_.overflowBytes;
    const uint16_t capGlyphs = core ? budget_.coreGlyphs : budget_.overflowGlyphs;
    const Counts& c = tiers_[idx(t)];
    return c.glyphs < capGlyphs && c.bytes + bytes <= capBytes;
  }

  Budget budget_;
  Counts tiers_[2];
  bool coreSealed_ = false;
};

}  // namespace ttfcache
