#pragma once

#include <atomic>

// One-bit latch for a touch-controller INT edge. An interrupt handler calls set(); the idle loop calls consume().
// Edges that arrive before a consume collapse into one. It only shortens the awake idle nap: touch input itself is
// still read through the input manager, so a stray edge costs one extra poll and never creates input.
class TouchEdgeLatch {
 public:
  // Safe from an interrupt handler (lock-free store).
  void set() { pending.store(true, std::memory_order_release); }

  // True once per latched edge, then clears.
  bool consume() { return pending.exchange(false, std::memory_order_acq_rel); }

 private:
  std::atomic<bool> pending{false};
};
