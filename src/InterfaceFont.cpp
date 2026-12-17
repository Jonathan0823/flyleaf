#include "InterfaceFont.h"

#include <FontCacheManager.h>
#include <GfxRenderer.h>
#include <HalStorage.h>
#include <Logging.h>
#include <Memory.h>
#include <SdCardFontRegistry.h>
#include <VectorFontSupport.h>

#include <atomic>
#include <cstring>
#include <string>

#include "CrossPointSettings.h"
#include "SdCardFontSystem.h"
#include "activities/RenderLock.h"
#include "components/UiFontPlan.h"
#include "components/UiTextSize.h"
#include "fontIds.h"

#if CROSSPOINT_VECTOR_FONTS
#include <FontPsram.h>
#include <TtfEpdFont.h>
#include <TtfPrefixSizing.h>
#include <esp_heap_caps.h>

#include <memory>
#endif

namespace interfacefont {

#if CROSSPOINT_VECTOR_FONTS
namespace {

constexpr const char* kTag = "UIFNT";

// Style roles the interface uses: regular and bold. Italic never draws in the interface.
constexpr uint8_t kStyleCount = 2;

// One style source: the file stays open and streams from SD behind a PSRAM prefix cache of its head.
struct Source {
  freeink::font::PsramVector<uint8_t> bytes;
  HalFile file;
  unsigned long size = 0;
  bool present = false;
};

// Glyph caches: UI strings are short, so the faces stay small (PSRAM-backed like the reader's).
constexpr size_t kBodyCacheBytes = 32 * 1024;
constexpr uint16_t kBodyMaxGlyphs = 768;
constexpr size_t kBorrowerCacheBytes = 16 * 1024;
constexpr uint16_t kBorrowerMaxGlyphs = 384;

struct State {
  Source sources[kStyleCount];
  std::string sourcesFamily;  // family the open sources belong to ("" = none)
  // body is the master (owns the FreeType faces); small and title borrow its faces and die first.
  std::unique_ptr<TtfEpdFont> body, small, title;
  bool active = false;  // faces registered under the interface ids
  bool shared = false;  // faces borrow the reader master (no sources of their own)
  std::string activeFamily;
  uifont::PointSizes activeSizes{};
};

State& state() {
  static State s;
  return s;
}

// The three interface font ids, with the face each one shows. Small is regular-only; without a bold
// file, bold text draws the regular face.
struct UiFace {
  int id;
  std::unique_ptr<TtfEpdFont> State::* font;
  bool allowBold;
};
const UiFace kUiFaces[] = {
    {SMALL_FONT_ID, &State::small, false}, {UI_10_FONT_ID, &State::body, true}, {UI_12_FONT_ID, &State::title, true}};

unsigned long prefixRead(void* ctx, const unsigned long offset, unsigned char* buffer, const unsigned long count) {
  auto* s = static_cast<Source*>(ctx);
  const unsigned long cached = s->bytes.size();
  if (offset < cached) {
    const unsigned long fromCache = (offset + count <= cached) ? count : cached - offset;
    if (count == 0) return 0;  // seek probe
    memcpy(buffer, s->bytes.data() + offset, fromCache);
    if (fromCache == count) return count;
    return fromCache +
           SdCardFontRegistry::halFileRead(&s->file, offset + fromCache, buffer + fromCache, count - fromCache);
  }
  return SdCardFontRegistry::halFileRead(&s->file, offset, buffer, count);
}

void freeSources(State& st) {
  for (auto& s : st.sources) {
    s.bytes.clear();
    freeink::font::PsramVector<uint8_t>().swap(s.bytes);  // actually release
    if (s.file) s.file.close();
    s.size = 0;
    s.present = false;
  }
  st.sourcesFamily.clear();
}

bool openSource(Source& s, const char* path) {
  HalFile f = Storage.open(path);
  if (!f) {
    LOG_ERR(kTag, "Failed to open %s", path);
    return false;
  }
  const size_t len = f.size();
  if (len == 0) {
    LOG_ERR(kTag, "Empty font file %s", path);
    f.close();
    return false;
  }
  s.file = std::move(f);
  // The table directory is ~2 KB: heap, not the task stack. No buffer: the min(file, 1 MB) fallback size.
  constexpr size_t kHeadBytes = 12 + 16 * ttfprefix::kMaxTables;
  const std::unique_ptr<uint8_t[]> head(new (std::nothrow) uint8_t[kHeadBytes]);
  size_t headLen = head ? (len < kHeadBytes ? len : kHeadBytes) : 0;
  if (headLen && (!s.file.seek(0) || static_cast<size_t>(s.file.read(head.get(), headLen)) != headLen)) headLen = 0;
  const size_t prefix = ttfprefix::prefixBytes(head.get(), headLen, len);
  if (heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM) > prefix + 256 * 1024) {
    s.bytes.resize(prefix);
    if (s.bytes.size() == prefix && s.file.seek(0) &&
        static_cast<size_t>(s.file.read(s.bytes.data(), prefix)) == prefix) {
      LOG_DBG(kTag, "Cached %u KB TTF prefix in PSRAM (of %u KB)", static_cast<unsigned>(prefix / 1024),
              static_cast<unsigned>(len / 1024));
    } else {
      s.bytes.clear();  // fall back to pure streaming
      freeink::font::PsramVector<uint8_t>().swap(s.bytes);
      LOG_DBG(kTag, "TTF prefix cache unavailable (%u KB wanted), pure streaming",
              static_cast<unsigned>(prefix / 1024));
    }
  }
  s.size = static_cast<unsigned long>(len);
  s.present = true;
  return true;
}

// Opens regular (required) and bold (optional) for the family. False when regular is unavailable.
bool openSources(State& st, const SdCardFontFamilyInfo& family) {
  char path[SdCardFontFamilyInfo::PATH_BUFFER_SIZE];
  for (const auto& file : family.files) {
    if (file.style >= kStyleCount || st.sources[file.style].present) continue;
    if (!family.filePath(file, path, sizeof(path))) {
      LOG_ERR(kTag, "Font path too long in family %s", family.name.c_str());
      continue;
    }
    openSource(st.sources[file.style], path);
  }
  if (!st.sources[0].present) return false;
  st.sourcesFamily = family.name;
  return true;
}

// Faces go before the sources: they read them.
void destroyFaces(State& st, GfxRenderer& renderer) {
  if (st.active) {
    for (const auto& ui : kUiFaces) {
      renderer.unregisterTtfFont(ui.id);
      renderer.removeFont(ui.id);
    }
  }
  st.title.reset();  // borrowers before the master
  st.small.reset();
  st.body.reset();
  st.active = false;
  st.shared = false;
  st.activeFamily.clear();
}

void addSources(State& st, TtfEpdFont& font) {
  for (uint8_t i = 0; i < kStyleCount; ++i) {
    if (st.sources[i].present) font.addStreamSource(i, &prefixRead, &st.sources[i], st.sources[i].size);
  }
}

bool allocFaces(State& st) {
  st.body = makeUniqueNoThrow<TtfEpdFont>();
  st.small = makeUniqueNoThrow<TtfEpdFont>();
  st.title = makeUniqueNoThrow<TtfEpdFont>();
  if (!st.body || !st.small || !st.title) {
    LOG_ERR(kTag, "OOM: interface faces");
    return false;
  }
  return true;
}

// Sizes the small and title faces (and the body when bodyBorrows) as borrowers of master's faces.
bool loadBorrowers(State& st, TtfEpdFont& master, const uifont::PointSizes& sizes, const bool bodyBorrows) {
  if (bodyBorrows && !st.body->loadSharing(master, sizes.body, true, kBodyCacheBytes, kBodyMaxGlyphs)) return false;
  if (!st.small->loadSharing(master, sizes.small, true, kBorrowerCacheBytes, kBorrowerMaxGlyphs) ||
      !st.title->loadSharing(master, sizes.title, true, kBodyCacheBytes, kBodyMaxGlyphs)) {
    return false;
  }
  return true;
}

// Own sources: the body face is the master (FreeType faces over the open sources).
bool buildFaces(State& st, const uifont::PointSizes& sizes) {
  if (!allocFaces(st)) return false;
  addSources(st, *st.body);
  if (!st.body->load(sizes.body, /*twoBit=*/true, kBodyCacheBytes, kBodyMaxGlyphs)) {
    LOG_ERR(kTag, "FreeInkFont could not load the interface font");
    return false;
  }
  if (!loadBorrowers(st, *st.body, sizes, /*bodyBorrows=*/false)) {
    LOG_ERR(kTag, "Could not size the interface faces");
    return false;
  }
  st.body->build(" ");
  return true;
}

// Same family as the reader: all three faces borrow the reader master (#226 contract). They are destroyed by
// releaseShared() before the master unloads or reloads.
bool buildSharedFaces(State& st, TtfEpdFont& master, const uifont::PointSizes& sizes) {
  if (!allocFaces(st)) return false;
  if (!loadBorrowers(st, master, sizes, /*bodyBorrows=*/true)) {
    LOG_ERR(kTag, "Could not size the shared interface faces");
    return false;
  }
  return true;
}

void registerFaces(State& st, GfxRenderer& renderer, const bool bold) {
  for (const auto& ui : kUiFaces) {
    TtfEpdFont* font = (st.*ui.font).get();
    renderer.removeFont(ui.id);  // the built-in family
    renderer.unregisterTtfFont(ui.id);
    renderer.insertFont(ui.id, ui.allowBold && bold ? font->family() : font->regularFamily());
    renderer.registerTtfFont(ui.id, font);
  }
  // Scripts the TTF lacks (Hebrew, Arabic, ...) draw in the built-in Normal faces; CJK still reaches
  // the reader-font fallback behind them.
  uitextsize::setBuiltInScriptFallbacks(renderer);
}

}  // namespace
#endif  // CROSSPOINT_VECTOR_FONTS

namespace {
std::atomic<bool> applyRequested{false};
std::atomic<bool> filesChanged{false};
}  // namespace

void requestApply() { applyRequested.store(true, std::memory_order_release); }

void markFilesChanged() { filesChanged.store(true, std::memory_order_release); }

bool applyIfRequested(GfxRenderer& renderer, const SdCardFontRegistry& registry) {
  if (!applyRequested.exchange(false, std::memory_order_acquire)) return false;
  RenderLock lock;  // the render task may be drawing with the fonts this replaces
  apply(renderer, registry);
  return true;
}

void releaseShared(GfxRenderer& renderer) {
#if CROSSPOINT_VECTOR_FONTS
  State& st = state();
  if (!st.active || !st.shared) return;
  // The faces read the reader master that is about to unload or reload: drop them now and keep the
  // built-in faces registered until the caller rebuilds through apply().
  destroyFaces(st, renderer);
  uitextsize::setInterfaceFontState(/*present=*/true, /*loaded=*/false);
  uitextsize::registerBuiltIn(renderer);
  if (auto* cache = renderer.getFontCacheManager()) cache->clearCache();
#else
  (void)renderer;
#endif
}

void apply(GfxRenderer& renderer, const SdCardFontRegistry& registry) {
#if CROSSPOINT_VECTOR_FONTS
  State& st = state();
  const char* name = SETTINGS.interfaceFontName;
  const bool chosen = name[0] != '\0';
  const SdCardFontFamilyInfo* family = chosen ? registry.findFamily(name) : nullptr;
  const bool present = family && family->vector;
  // Sizes the TTF would get: the planner decides, asked as if the family were there and loaded.
  const uifont::PointSizes want =
      uifont::plan({true, chosen, /*familyPresent=*/true, /*familyLoaded=*/true, SETTINGS.uiTextSize}).sizes;
  // Borrow the reader master when it is the same family: no second source set or master.
  const SdCardFontSystem::ReaderFace reader = chosen ? sdFontSystem.readerFace(name) : SdCardFontSystem::ReaderFace{};
  TtfEpdFont* master = reader.master;
  const bool share = master != nullptr;
  // Files replaced on the card under the same name: the open sources and their cached prefix are stale.
  const bool stale = filesChanged.exchange(false, std::memory_order_acq_rel);
  const bool sameAsActive =
      present && !stale && st.active && st.activeFamily == name && st.activeSizes == want && st.shared == share;
  if (sameAsActive) return;
  if (!chosen && !st.active) {
    uitextsize::apply(renderer);  // built-in faces (idempotent)
    return;
  }

  const bool wasActive = st.active;
  // What is registered now (the setting may already name the new tier): the reader-font UI fallbacks
  // were sized for these.
  const uifont::PointSizes before = st.active ? st.activeSizes : uifont::tierSizes(uifont::kTierNormal);
  bool loaded = false;
  if (!present) {
    if (chosen) LOG_ERR(kTag, "Interface font %s is not on the card: using built-in", name);
  } else {
    const bool reuseSources = !share && !stale && st.sourcesFamily == name && st.sources[0].present;
    destroyFaces(st, renderer);
    if (!reuseSources) freeSources(st);  // sharing never keeps sources of its own
    if (share) {
      loaded = buildSharedFaces(st, *master, want);
    } else if (reuseSources || openSources(st, *family)) {
      loaded = buildFaces(st, want);
    } else {
      LOG_ERR(kTag, "Interface font %s: regular file failed to open: using built-in", name);
    }
  }

  if (loaded) {
    // A bold file that cannot draw (unreadable or corrupt) leaves bold text on the regular face.
    const bool boldFile = share ? reader.hasBold : st.sources[1].present;
    registerFaces(st, renderer, boldFile && st.body->styleReady(1));
    st.active = true;
    st.shared = share;
    st.activeFamily = name;
    st.activeSizes = want;
    uitextsize::setInterfaceFontState(present, true);
    if (auto* cache = renderer.getFontCacheManager()) cache->clearCache();
    LOG_DBG(kTag, "Interface font %s @ %u/%u/%u pt%s", name, want.small, want.body, want.title,
            share ? " (shares reader faces)" : "");
  } else {
    destroyFaces(st, renderer);
    freeSources(st);
    uitextsize::setInterfaceFontState(present, false);
    // Already on the built-in faces (a repeated failure): leave them and the font cache alone.
    if (wasActive) {
      uitextsize::registerBuiltIn(renderer);
      if (auto* cache = renderer.getFontCacheManager()) cache->clearCache();
    }
  }

  // Reader-font UI fallbacks were sized for the previous interface sizes.
  if (before != uitextsize::current()) sdFontSystem.rebuildUiFallbacks(renderer);
#else
  (void)registry;
  uitextsize::apply(renderer);
#endif
}

}  // namespace interfacefont
