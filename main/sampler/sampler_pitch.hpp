// SPDX-License-Identifier: MIT
// Copyright (c) 2026 InstaChord Corp.

#ifndef KANTAN_SAMPLER_PITCH_HPP
#define KANTAN_SAMPLER_PITCH_HPP

#include <stdint.h>
#include <limits.h>

namespace sampler_ns::sampler_pitch {

// One octave of equal-tempered ratios in Q16. The remaining octaves are
// exact binary shifts, so every MIDI note remains distinct even when the
// authored PCM root is near either end of the 0-127 note range.
static constexpr uint32_t semitone_ratio_q16[12] = {
  65536, 69433, 73562, 77936, 82570, 87480,
  92682, 98199, 104032, 110218, 116772, 123715,
};

// Sample Edit Pitch spans one octave below and above normal playback. Use
// equal-tempered semitones in both directions, rather than fixed Q8 offsets
// whose musical interval changes as the playback rate moves away from 100%.
static constexpr uint16_t edit_pitch_semitones_q8[25] = {
  128, 136, 144, 152, 161, 171, 181, 192, 203, 215, 228, 242,
  256, 271, 287, 304, 323, 342, 362, 384, 406, 431, 456, 483, 512,
};

// Older projects can contain ratios between steps. Compare against the
// geometric midpoint (halfway in cents) without a logarithm on each redraw.
inline int edit_pitch_semitones(uint16_t current)
{
  const uint32_t squared = uint32_t(current) * current;
  for (int i = 0; i < 24; ++i) {
    if (squared < uint32_t(edit_pitch_semitones_q8[i]) * edit_pitch_semitones_q8[i + 1]) {
      return i - 12;
    }
  }
  return 12;
}

inline uint16_t step_edit_pitch_q8(uint16_t current, int diff)
{
  if (!diff) { return current; }
  constexpr int last = sizeof(edit_pitch_semitones_q8)
                     / sizeof(edit_pitch_semitones_q8[0]) - 1;
  if (diff > 0) {
    int next = 0;
    while (next <= last && edit_pitch_semitones_q8[next] <= current) { ++next; }
    const int64_t target = (int64_t)next + diff - 1;
    return edit_pitch_semitones_q8[target > last ? last : (int)target];
  }
  int previous = last;
  while (previous >= 0 && edit_pitch_semitones_q8[previous] >= current) { --previous; }
  const int64_t target = (int64_t)previous + diff + 1;
  return edit_pitch_semitones_q8[target < 0 ? 0 : (int)target];
}

inline uint32_t note_ratio_q16(uint8_t root_note, uint8_t note)
{
  int delta = (int)note - (int)root_note;
  int octave = delta / 12;
  int semitone = delta % 12;
  if (semitone < 0) {
    semitone += 12;
    --octave;
  }
  uint64_t ratio = semitone_ratio_q16[semitone];
  if (octave >= 0) {
    ratio <<= octave;
  } else {
    const unsigned shift = (unsigned)-octave;
    ratio = (ratio + (1ull << (shift - 1))) >> shift;
  }
  if (ratio < 1) { return 1; }
  return ratio > UINT32_MAX ? UINT32_MAX : (uint32_t)ratio;
}

inline uint32_t note_pitch_q16(uint16_t base_pitch_q8, uint8_t root_note, uint8_t note)
{
  const uint64_t scaled = (uint64_t)note_ratio_q16(root_note, note) * base_pitch_q8;
  const uint64_t rounded = (scaled + 128u) >> 8;
  if (rounded < 1) { return 1; }
  return rounded > UINT32_MAX ? UINT32_MAX : (uint32_t)rounded;
}

} // namespace sampler_ns::sampler_pitch

#endif
