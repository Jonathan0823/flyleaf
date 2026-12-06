#pragma once

#include <string.h>
#include <strings.h>

#include <string>

// Credential stores no web request (file manager, plugin endpoints) or plugin
// manifest may read or write: their passwords are obfuscated with a device
// key, so the files must stay on the device.
// Mirrors the getFilePath() of WifiCredentialStore, OpdsServerStore and
// KOReaderCredentialStore. Prefix match, so the stores' temp/backup siblings
// are covered too. Also the whole /.flyleaf folder (Records, docs/adr/0001):
// the firmware alone changes the owner's data, and the folder itself can't be
// deleted or renamed from the web file manager.
namespace protectedpaths {

inline constexpr const char* SENSITIVE_FILES[] = {"/.crosspoint/wifi.json", "/.crosspoint/opds.json",
                                                  "/.crosspoint/koreader.json", "/.flyleaf"};

// SdFat also opens a name by its generated 8.3 alias (".crosspoint" is
// CROSSP~1, or CRO~1A2B after a collision), which no spelling check can map
// back to the long name. Returns the '~' of such a name, or nullptr.
inline const char* shortAliasTilde(const char* first, const char* last) {
  const char* tilde = static_cast<const char*>(memchr(first, '~', static_cast<size_t>(last - first)));
  if (!tilde || tilde + 1 >= last) return nullptr;
  const char c = tilde[1];
  if (!((c >= '0' && c <= '9') || (c >= 'A' && c <= 'F') || (c >= 'a' && c <= 'f'))) return nullptr;
  const char* dot = static_cast<const char*>(memchr(first, '.', static_cast<size_t>(last - first)));
  const size_t base = static_cast<size_t>((dot ? dot : last) - first);
  const size_t ext = dot ? static_cast<size_t>(last - dot - 1) : 0;
  return base <= 8 && ext <= 3 ? tilde : nullptr;
}

// An alias keeps the start of its long name (leading dot dropped), so only
// one whose start matches could open a protected folder.
inline bool aliasCouldName(const char* first, const char* tilde, const char* longName) {
  const size_t n = static_cast<size_t>(tilde - first);
  return n <= strlen(longName) && strncasecmp(first, longName, n) == 0;
}

// An alias that could open a protected folder (depth 0) or a store inside
// /.crosspoint (depth 1). Other aliases (/Books/NOTE~1.PDF) are ordinary files.
// A folder named ".crosspoint" or ".flyleaf" gets an alias without an
// extension, so /CROSSP~1.PDF is some other file.
inline bool isProtectedAlias(const char* first, const char* last, int depth, const std::string& parent) {
  const char* tilde = shortAliasTilde(first, last);
  if (!tilde) return false;
  if (depth == 0) {
    if (memchr(tilde, '.', static_cast<size_t>(last - tilde)) != nullptr) return false;
    return aliasCouldName(first, tilde, "CROSSPOINT") || aliasCouldName(first, tilde, "FLYLEAF");
  }
  return depth == 1 && strcasecmp(parent.c_str(), "/.crosspoint") == 0;
}

inline bool isSensitivePath(const char* path) {
  // Canonicalise first ("//", "/./" and ".." would otherwise dodge the prefix
  // match while still opening the same file).
  std::string canon;
  canon.reserve(strlen(path) + 1);
  int depth = 0;
  for (const char* seg = path; *seg;) {
    while (*seg == '/') seg++;
    const char* end = strchr(seg, '/');
    const size_t len = end ? static_cast<size_t>(end - seg) : strlen(seg);
    if (len == 2 && seg[0] == '.' && seg[1] == '.') {
      const size_t slash = canon.rfind('/');
      canon.erase(slash == std::string::npos ? 0 : slash);
      if (depth > 0) depth--;
    } else {
      // SdFat skips leading spaces and drops trailing dots and spaces when it
      // opens a name, so compare the name it would actually open.
      const char* first = seg;
      const char* last = seg + len;
      while (first < last && *first == ' ') first++;
      while (last > first && (last[-1] == '.' || last[-1] == ' ')) last--;
      // The stores sit two levels deep; an alias further down cannot reach one.
      if (isProtectedAlias(first, last, depth, canon)) return true;
      if (first < last) {
        canon += '/';
        canon.append(first, static_cast<size_t>(last - first));
        depth++;
      }
    }
    seg += len;
  }
  for (const char* file : SENSITIVE_FILES) {
    // FAT names are case-insensitive.
    if (strncasecmp(canon.c_str(), file, strlen(file)) == 0) return true;
  }
  return false;
}

// A plugin-supplied path (web request or device.json): absolute, no parent
// refs, not a credential store.
inline bool isPluginPath(const std::string& p) {
  return p.size() > 1 && p[0] == '/' && p.find("..") == std::string::npos && !isSensitivePath(p.c_str());
}

}  // namespace protectedpaths
