#include "ArtworkPreview.h"

#include <Bitmap.h>

namespace artworkpreview {

Check check(Bitmap& bitmap, const int screenWidth, const int screenHeight) {
  if (bitmap.parseHeaders() != BmpReaderError::Ok) return Check::Invalid;
  if (bitmap.getWidth() != screenWidth || bitmap.getHeight() != screenHeight || bitmap.getBpp() > 2) {
    return Check::NotScreenReady;
  }
  return Check::Ok;
}

}  // namespace artworkpreview
