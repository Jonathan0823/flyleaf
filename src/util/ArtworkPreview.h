#pragma once

class Bitmap;

// On-device preview of lock-screen artwork sent from the web Artwork page.
namespace artworkpreview {

// The page uploads the preview here; /sleep.bmp stays untouched until the page applies it.
constexpr char PREVIEW_PATH[] = "/sleep-preview.bmp";

enum class Check { Ok, Invalid, NotScreenReady };

// Parses the headers and reports whether the BMP is drawable as-is: exactly screen-sized with at most 2 bpp,
// the same rule the Custom sleep screen uses for /sleep.bmp.
Check check(Bitmap& bitmap, int screenWidth, int screenHeight);

}  // namespace artworkpreview
