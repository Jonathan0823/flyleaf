#pragma once
#include <cstddef>
#include <cstdint>

// Sizing of the PSRAM prefix cache kept for a streamed TTF source. The per-glyph
// tables (cmap, loca, hmtx, GPOS...) sit before the multi-MB outline table, so
// only the bytes up to the end of the last non-outline table are worth caching.
namespace ttfprefix {

constexpr size_t kMaxPrefix = 1024 * 1024;
constexpr size_t kRoundTo = 4096;
// Table directories larger than this are treated as garbage.
constexpr uint16_t kMaxTables = 128;

namespace detail {
inline uint32_t be32(const uint8_t* p) {
  return (static_cast<uint32_t>(p[0]) << 24) | (static_cast<uint32_t>(p[1]) << 16) |
         (static_cast<uint32_t>(p[2]) << 8) | static_cast<uint32_t>(p[3]);
}
inline bool tagIs(const uint8_t* p, const char* tag) {
  return p[0] == static_cast<uint8_t>(tag[0]) && p[1] == static_cast<uint8_t>(tag[1]) &&
         p[2] == static_cast<uint8_t>(tag[2]) && p[3] == static_cast<uint8_t>(tag[3]);
}
}  // namespace detail

constexpr size_t fallbackBytes(const size_t fileLen) { return fileLen < kMaxPrefix ? fileLen : kMaxPrefix; }

// head: the first bytes of the file (at least the sfnt table directory);
// fileLen: total file length. Returns how many leading bytes to cache.
inline size_t prefixBytes(const uint8_t* head, const size_t headLen, const size_t fileLen) {
  const size_t fallback = fallbackBytes(fileLen);
  if (head == nullptr || headLen < 12) return fallback;

  const bool sfnt = (head[0] == 0 && head[1] == 1 && head[2] == 0 && head[3] == 0) || detail::tagIs(head, "true") ||
                    detail::tagIs(head, "OTTO");
  if (!sfnt) return fallback;  // .ttc ("ttcf"), unknown or garbage

  const uint16_t numTables = static_cast<uint16_t>((head[4] << 8) | head[5]);
  if (numTables == 0 || numTables > kMaxTables || headLen < 12 + static_cast<size_t>(numTables) * 16) return fallback;

  bool haveOutline = false;
  uint32_t outlineOffset = 0;
  for (uint16_t i = 0; i < numTables; i++) {
    const uint8_t* rec = head + 12 + static_cast<size_t>(i) * 16;
    if (detail::tagIs(rec, "glyf") || detail::tagIs(rec, "CFF ") || detail::tagIs(rec, "CFF2")) {
      if (haveOutline) return fallback;  // more than one outline table
      haveOutline = true;
      outlineOffset = detail::be32(rec + 8);
    }
  }
  if (!haveOutline) return fallback;

  uint64_t end = 0;
  for (uint16_t i = 0; i < numTables; i++) {
    const uint8_t* rec = head + 12 + static_cast<size_t>(i) * 16;
    if (detail::tagIs(rec, "glyf") || detail::tagIs(rec, "CFF ") || detail::tagIs(rec, "CFF2")) continue;
    const uint32_t off = detail::be32(rec + 8);
    const uint32_t len = detail::be32(rec + 12);
    if (off >= outlineOffset) return fallback;  // outline table is not last
    const uint64_t e = static_cast<uint64_t>(off) + len;
    if (e > end) end = e;
  }
  if (end == 0 || end > outlineOffset) return fallback;

  const uint64_t rounded = (end + kRoundTo - 1) / kRoundTo * kRoundTo;
  uint64_t out = rounded < kMaxPrefix ? rounded : kMaxPrefix;
  if (out > fileLen) out = fileLen;
  return static_cast<size_t>(out);
}

}  // namespace ttfprefix
