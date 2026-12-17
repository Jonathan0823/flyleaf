#pragma once

#include <string>
#include <string_view>

namespace FsHelpers {

inline std::string normalisePath(const std::string& path) { return path; }
inline std::string decodeUriEscapes(const std::string& path) { return path; }

inline bool hasExtension(const std::string_view name, const std::string_view ext) {
  return name.size() >= ext.size() && name.substr(name.size() - ext.size()) == ext;
}
inline bool hasPngExtension(const std::string_view name) { return hasExtension(name, ".png"); }
inline bool hasJpgExtension(const std::string_view name) {
  return hasExtension(name, ".jpg") || hasExtension(name, ".jpeg");
}
inline bool hasGifExtension(const std::string_view name) { return hasExtension(name, ".gif"); }

}  // namespace FsHelpers
