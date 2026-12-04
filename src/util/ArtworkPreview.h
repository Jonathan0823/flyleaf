#pragma once

#include <cstddef>
#include <cstdint>

class Bitmap;

// On-device preview of lock-screen artwork sent from the web Artwork page.
namespace artworkpreview {

// The page uploads the preview here; /sleep.bmp stays untouched until the page applies it.
constexpr char PREVIEW_PATH[] = "/sleep-preview.bmp";
constexpr char SLEEP_PATH[] = "/sleep.bmp";

enum class Check { Ok, Missing, Invalid, NotScreenReady, Truncated };

// Parses the headers and reports whether the BMP is drawable as-is: exactly screen-sized with at most 2 bpp,
// the same rule the Custom sleep screen uses for /sleep.bmp. fileSize must cover every pixel row, so a short
// upload is reported as Truncated instead of being applied.
Check check(Bitmap& bitmap, size_t fileSize, int screenWidth, int screenHeight);
// check() on a file; logs the reason when the file is not screen-ready.
Check checkFile(const char* path, int screenWidth, int screenHeight);

// Preview lifecycle on the File Transfer screen. While Drawing, the render task reads PREVIEW_PATH and nothing
// else may change or remove it; in every other state only the main loop touches the file.
enum class State : uint8_t {
  Closed,   // File Transfer screen shown, no preview
  Drawing,  // render task is drawing the preview
  Shown,    // preview on the panel
  Closing,  // next render redraws the File Transfer screen with a full refresh
};

// Name reported by GET /api/artwork/preview: "closed", "drawing" or "shown".
const char* stateName(State state);

}  // namespace artworkpreview
