// SPDX-License-Identifier: MIT
#pragma once
#include <stdint.h>
namespace sampler_ns {
inline bool parse_mp3_frame_header(const uint8_t* bytes, uint32_t* frame_bytes,
                                   uint32_t* sample_rate, uint16_t* samples)
{
  const uint32_t header = ((uint32_t)bytes[0] << 24) | ((uint32_t)bytes[1] << 16)
                        | ((uint32_t)bytes[2] << 8) | bytes[3];
  if ((header & 0xFFE00000u) != 0xFFE00000u) { return false; }
  const uint8_t version = (header >> 19) & 3u;
  const uint8_t layer = (header >> 17) & 3u;
  const uint8_t bitrate_index = (header >> 12) & 15u;
  const uint8_t rate_index = (header >> 10) & 3u;
  if (version == 1u || layer != 1u || bitrate_index == 0u
   || bitrate_index == 15u || rate_index == 3u) { return false; }
  static constexpr uint16_t bitrate_mpeg1[16] = {
    0, 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320, 0
  };
  static constexpr uint16_t bitrate_mpeg2[16] = {
    0, 8, 16, 24, 32, 40, 48, 56, 64, 80, 96, 112, 128, 144, 160, 0
  };
  static constexpr uint32_t base_rates[3] = { 44100u, 48000u, 32000u };
  uint32_t rate = base_rates[rate_index];
  if (version == 2u) { rate /= 2u; }
  else if (version == 0u) { rate /= 4u; }
  const uint32_t bitrate = (version == 3u ? bitrate_mpeg1[bitrate_index]
                                          : bitrate_mpeg2[bitrate_index]) * 1000u;
  const uint32_t padding = (header >> 9) & 1u;
  const uint32_t length = ((version == 3u ? 144u : 72u) * bitrate) / rate + padding;
  if (length < 24u || length > 2048u) { return false; }
  if (frame_bytes) { *frame_bytes = length; }
  if (sample_rate) { *sample_rate = rate; }
  if (samples) { *samples = version == 3u ? 1152u : 576u; }
  return true;
}

}
