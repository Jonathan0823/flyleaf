#pragma once
#include <cstddef>

// GPOS kerning budget policy for streamed TTF faces. Every TTF source streams
// from SD; each face may keep an owned copy of GPOS (+ GDEF) up to this many
// bytes. A font whose tables exceed it falls back to legacy 'kern' kerning.
namespace ttfkerning {

constexpr size_t kGposBudgetPsram = 256 * 1024;

// Boards without PSRAM get no GPOS copy (it would compete for internal DRAM).
constexpr size_t gposBudgetBytes(const bool hasPsram) { return hasPsram ? kGposBudgetPsram : 0; }

}  // namespace ttfkerning
