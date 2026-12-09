#pragma once

#include <string_view>

class GfxRenderer;

// File Transfer "server running" body for a wide viewport (desk mode, 800x480). The portrait layout
// stacks the QR codes vertically and runs off a 480-high screen, so this puts them side by side.
// The header, sub header and button hints stay with the activity.
struct FileTransferLandscapeView {
  bool apMode = false;
  // Read-only views, not necessarily null-terminated: the caller keeps the storage alive for the call.
  std::string_view ssid;          // AP mode: the network to join (also the Wi-Fi QR payload)
  std::string_view primaryUrl;    // the address the QR code opens
  std::string_view secondaryUrl;  // fallback address, already prefixed ("or http://...")
  std::string_view tasksUrl;      // the Tasks page
  std::string_view expensesUrl;   // the Expenses page
};

void drawFileTransferLandscape(GfxRenderer& renderer, const FileTransferLandscapeView& view);
