#include "ArtworkPreview.h"

#include <Bitmap.h>
#include <HalStorage.h>
#include <Logging.h>

namespace artworkpreview {

Check check(Bitmap& bitmap, const size_t fileSize, const int screenWidth, const int screenHeight) {
  if (bitmap.parseHeaders() != BmpReaderError::Ok) return Check::Invalid;
  if (bitmap.getWidth() != screenWidth || bitmap.getHeight() != screenHeight || bitmap.getBpp() > 2) {
    return Check::NotScreenReady;
  }
  const uint64_t needed = static_cast<uint64_t>(bitmap.getDataOffset()) +
                          static_cast<uint64_t>(bitmap.getRowBytes()) * static_cast<uint64_t>(bitmap.getHeight());
  if (fileSize < needed) return Check::Truncated;
  return Check::Ok;
}

Check checkFile(const char* path, const int screenWidth, const int screenHeight) {
  HalFile file;
  if (!Storage.openFileForRead("ART", path, file)) {
    LOG_ERR("ART", "Cannot open %s", path);
    return Check::Missing;
  }
  Bitmap bitmap(file);
  const Check result = check(bitmap, file.size(), screenWidth, screenHeight);
  if (result != Check::Ok) LOG_ERR("ART", "Not a screen-ready BMP: %s", path);
  return result;
}

const char* stateName(const State state) {
  switch (state) {
    case State::Drawing:
      return "drawing";
    case State::Shown:
      return "shown";
    case State::Closed:
    case State::Closing:
      break;
  }
  return "closed";
}

}  // namespace artworkpreview
