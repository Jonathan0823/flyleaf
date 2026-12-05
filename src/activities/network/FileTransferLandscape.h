#pragma once

#include <string>

class GfxRenderer;

// File Transfer "server running" body for a wide viewport (desk mode, 800x480). The portrait layout
// stacks the QR codes vertically and runs off a 480-high screen, so this puts them side by side.
// The header, sub header and button hints stay with the activity.
struct FileTransferLandscapeView {
  bool apMode = false;
  std::string ssid;          // AP mode: the network to join (also the Wi-Fi QR payload)
  std::string primaryUrl;    // the address the QR code opens
  std::string secondaryUrl;  // fallback address, already prefixed ("or http://...")
};

void drawFileTransferLandscape(GfxRenderer& renderer, const FileTransferLandscapeView& view);
