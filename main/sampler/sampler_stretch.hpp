// SPDX-License-Identifier: MIT
#pragma once

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <cstdlib>

namespace sampler_ns::stretch {

inline uint32_t map_frame(uint32_t frame, uint32_t from, uint32_t to)
{
  return (uint32_t)(((uint64_t)frame * to + from / 2) / from);
}

// One WSOLA hop per idle update. The overlap already lives in the destination.
// Predict each grain from absolute time so alignment errors never accumulate.
inline uint32_t render_hop(const int16_t* input, uint32_t frames, uint32_t rate,
                           int16_t* output, uint32_t length, uint32_t pos)
{
  const uint32_t hop = std::min<uint32_t>(rate / 50, std::min(frames, length) / 4);
  const uint32_t count = std::min(2 * hop, length - pos);
  const uint32_t expected = std::min(map_frame(pos, length, frames), frames - count);
  uint32_t best = expected;
  if (pos) {
    const uint32_t radius = hop / 2;
    const uint32_t first = expected - std::min(expected, radius);
    const uint32_t last = std::min(frames - count, expected + radius);
    uint32_t minimum = UINT32_MAX;
    const auto compare = [&](uint32_t candidate) {
      uint32_t error = 0;
      for (uint32_t i = 0; i < hop; i += 8) {
        const int delta = (int)output[pos + i] - input[candidate + i];
        error += (uint32_t)std::abs(delta);
        if (error >= minimum) { return; }
      }
      minimum = error;
      best = candidate;
    };
    compare(expected);
    for (uint32_t i = first; i <= last; i += 4) { compare(i); }
    const uint32_t fine_end = std::min<uint32_t>(last, best + 3);
    for (uint32_t i = best - std::min<uint32_t>(3, best - first); i <= fine_end; ++i) {
      compare(i);
    }
    for (uint32_t i = 0; i < hop; ++i) {
      const int32_t a = output[pos + i];
      const int32_t b = input[best + i];
      output[pos + i] = (int16_t)(a + (b - a) * (int32_t)i / (int32_t)hop);
    }
  }
  const uint32_t offset = pos ? hop : 0;
  memcpy(output + pos + offset, input + best + offset, (count - offset) * sizeof(int16_t));
  return pos + count == length ? length : pos + hop;
}

} // namespace sampler_ns::stretch
