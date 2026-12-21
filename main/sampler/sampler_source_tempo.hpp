// SPDX-License-Identifier: MIT
#ifndef KANTAN_SAMPLER_SOURCE_TEMPO_HPP
#define KANTAN_SAMPLER_SOURCE_TEMPO_HPP

#include <stddef.h>
#include <stdint.h>

namespace kanplay_ns { struct storage_read_stream_t; }

namespace sampler_ns {
// BPM in hundredths. Zero denotes an absent or unsupported tempo.
uint16_t read_source_tempo(const uint8_t* data, size_t size);
uint16_t read_source_tempo(kanplay_ns::storage_read_stream_t* stream);
}

#endif
