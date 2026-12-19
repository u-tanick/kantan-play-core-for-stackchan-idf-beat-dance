// SPDX-License-Identifier: MIT
// Copyright (c) 2026 InstaChord Corp.

#ifndef KANTAN_SAMPLER_MP3_HPP
#define KANTAN_SAMPLER_MP3_HPP

#include <stddef.h>
#include <stdint.h>

namespace kanplay_ns { struct storage_read_stream_t; }

namespace sampler_ns {

enum class mp3_decode_result_t : uint8_t {
  ok,
  invalid_data,
  unsupported_format,
  too_long,
  over_budget,
  no_memory,
};

// MP3を演奏用の48kHz / mono / signed PCM16へ変換する。
// 成功時は呼び出し側がfree()するPSRAMバッファを返す。
mp3_decode_result_t decode_mp3_mono_48k(const uint8_t* data, size_t size,
                                        uint32_t max_frames, bool truncate,
                                        int16_t** pcm, uint32_t* frames);

// Header-only duration probe shared by Web Audio Beat and SD import.
struct mp3_preview_info_t {
  uint32_t frames = 0, source_rate = 0, trim_head = 0, offset = 0;
  uint32_t verified_source_frames = 0;
};
struct mp3_reader_t;
bool inspect_mp3_beat(kanplay_ns::storage_read_stream_t*, mp3_preview_info_t&);
mp3_reader_t* open_mp3_beat(kanplay_ns::storage_read_stream_t*, const mp3_preview_info_t&);
bool pump_mp3_beat(mp3_reader_t*, kanplay_ns::storage_read_stream_t*,
                   const mp3_preview_info_t&, int16_t*, uint32_t&);
void close_mp3_beat(mp3_reader_t*);

// The menu also verifies the decoded frame count before transferring PCM.
bool pump_mp3_beat(mp3_reader_t*, kanplay_ns::storage_read_stream_t*,
                   const mp3_preview_info_t&, int16_t*, uint32_t&, bool& done,
                   uint32_t base, uint32_t mask, unsigned passes);

// Validate the header estimate while decoding. Fall back to counting PCM
// when frame boundaries or actual decoder output disagree.
mp3_decode_result_t decode_mp3_stream_mono_48k(
  kanplay_ns::storage_read_stream_t* stream, uint32_t max_frames,
  size_t max_pcm_bytes, int16_t** pcm, uint32_t* frames,
  void (*progress)(void) = nullptr);

} // namespace sampler_ns

#endif
