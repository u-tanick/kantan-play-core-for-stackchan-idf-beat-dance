// SPDX-License-Identifier: MIT
#pragma once
#include <atomic>
#include <cstdint>

namespace sampler_ns {
// Both SD menu and File Editor must survive SD and decoder scheduling stalls.
constexpr uint32_t mp3_preview_start_frames(uint32_t rate) { return 2 * rate; }
constexpr uint32_t mp3_preview_refill_frames(uint32_t rate) { return rate; }

// The foreground publishes immutable PCM prefixes. The I2S consumer never
// waits, reads from SD, or wraps before the final frame is available.
class beat_preview_bus_t {
  std::atomic<const int16_t*> source{nullptr};
  std::atomic<bool> reading{false};
  std::atomic<uint32_t> ready{0};
  uint32_t length = 0, cursor = 0, refill = 0;
  // Written once before publishing the last prefix. The audio task reads
  // these fields only after acquiring ready == length.
  uint32_t loop_start = 0, loop_end = 0;
  bool waiting = false;
  // Monotonic frame counters, with at most one ring of unconsumed data.
  std::atomic<uint32_t> consumed{0};
  uint32_t mask = UINT32_MAX;
public:
  void start(const int16_t* data, uint32_t total, uint32_t available, uint32_t refill_frames = 0,
             uint32_t ring_mask = UINT32_MAX, uint32_t position = 0) {
    mask = ring_mask;
    consumed.store(position);
    refill = refill_frames;
    waiting = false;
    length = loop_end = total;
    loop_start = 0;
    cursor = position;
    ready.store(available);
    source.store(data);
  }
  uint32_t consumedFrames() const { return consumed.load(); }
  void publish(uint32_t available) { ready.store(available); }
  void finish(uint32_t start, uint32_t end) {
    loop_start = start;
    loop_end = end;
    ready.store(length);
  }
  void detach() { source.store(nullptr); }
  bool inUse() const { return reading.load(); }
  template<typename Block> void mix(Block& block) {
    if (!source.load()) return;
    reading.store(true);
    const auto* pcm = source.load();
    if (pcm) {
      const auto available = ready.load();
      const bool ring = mask != UINT32_MAX;
      const bool complete = !ring && available == length;
      const auto limit = complete ? loop_end : available;
      if (complete || limit - cursor >= refill) waiting = false;
      if (!waiting) for (auto& frame : block) {
        if (cursor == limit) { waiting = true; break; }
        frame.beat += int64_t(pcm[cursor++ & mask]) * (224 * 256);
        if (complete && cursor == limit) cursor = loop_start;
      }
      if (ring) consumed.store(cursor);
    }
    reading.store(false);
  }
};
inline beat_preview_bus_t beat_preview_bus;
}
