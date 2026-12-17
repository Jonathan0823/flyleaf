#pragma once

#include <cstddef>
#include <cstring>

// JSON persistence of the Interface Font setting (the stored vector family name, "" = Built-in).
// Templated on the JSON document type so the rules are testable on the host without ArduinoJson.
// Unlike the reader's SD font family, a family that is missing from the card is never cleared here:
// the interface falls back to Built-in at runtime and the stored name comes back with the font.
namespace uifont {

inline constexpr const char* kSettingKey = "interfaceFont";

// An empty name (Built-in) is left out of the file.
template <typename Doc>
void saveName(Doc& doc, const char* name) {
  if (name != nullptr && name[0] != '\0') doc[kSettingKey] = name;
}

// An absent or non-string value reads as "" (Built-in).
template <typename Doc>
void loadName(Doc& doc, char* dest, const size_t destSize) {
  if (dest == nullptr || destSize == 0) return;
  dest[0] = '\0';
  if (!doc[kSettingKey].template is<const char*>()) return;
  const char* raw = doc[kSettingKey].template as<const char*>();
  if (raw == nullptr) return;
  strncpy(dest, raw, destSize - 1);
  dest[destSize - 1] = '\0';
}

}  // namespace uifont
