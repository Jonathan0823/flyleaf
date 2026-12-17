#pragma once
// Host stand-in for lib/hal/HalMemory.h: the PSRAM-only allocation SdCardFont uses for its read buffer.
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <memory>

class HalMemory {
 public:
  struct PsramDeleter {
    void operator()(uint8_t* buffer) const { std::free(buffer); }
  };
  using PsramBuffer = std::unique_ptr<uint8_t[], PsramDeleter>;
  static PsramBuffer allocatePsram(size_t bytes) { return PsramBuffer(static_cast<uint8_t*>(std::malloc(bytes))); }
};
