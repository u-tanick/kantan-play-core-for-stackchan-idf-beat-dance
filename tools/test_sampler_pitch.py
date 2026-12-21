#!/usr/bin/env python3
"""Verify full-range, high-precision KANTAN Synth pitch ratios."""

import pathlib
import subprocess
import tempfile

ROOT = pathlib.Path(__file__).resolve().parents[1]

HARNESS = r'''
#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <initializer_list>
#include "main/sampler/sampler_pitch.hpp"

int main() {
  using sampler_ns::sampler_pitch::note_pitch_q16;
  using sampler_ns::sampler_pitch::note_ratio_q16;
  using sampler_ns::sampler_pitch::step_edit_pitch_q8;
  using sampler_ns::sampler_pitch::edit_pitch_semitones_q8;
  assert(note_ratio_q16(60, 60) == 65536);
  assert(note_ratio_q16(60, 72) == 131072);
  assert(note_ratio_q16(60, 48) == 32768);

  // The two factory tones which exposed the old +/-24-semitone clamp must
  // continue descending below MIDI 56/65 instead of repeating one pitch.
  for (uint8_t root : {uint8_t(80), uint8_t(89)}) {
    uint32_t previous_ratio = 0;
    uint32_t previous_step = 0;
    for (unsigned note = 0; note < 128; ++note) {
      const uint32_t ratio = note_pitch_q16(256, root, (uint8_t)note);
      const uint32_t step = (uint32_t)(((uint64_t)32000 * ratio) / 48000);
      assert(ratio > previous_ratio);
      assert(step > previous_step);
      previous_ratio = ratio;
      previous_step = step;
    }
  }

  // Preserve the Sample Edit pitch multiplier around the new note ratio.
  assert(note_pitch_q16(128, 60, 60) == 32768);
  assert(note_pitch_q16(512, 60, 60) == 131072);
  // Sample Edit Pitch must move one semitone in either direction, including
  // from values saved by the old 5%-step editor.
  using sampler_ns::sampler_pitch::edit_pitch_semitones;
  for (int steps = -12; steps <= 12; ++steps) {
    const auto ratio = step_edit_pitch_q8(256, steps);
    assert(ratio == std::lround(256 * std::exp2(steps / 12.0)));
    assert(edit_pitch_semitones(ratio) == steps);
  }
  assert(edit_pitch_semitones(263) == 0);
  assert(edit_pitch_semitones(264) == 1);
  assert(edit_pitch_semitones(248) == -1);
  assert(step_edit_pitch_q8(256, 1) == 271);
  assert(step_edit_pitch_q8(256, -1) == 242);
  assert(step_edit_pitch_q8(263, 1) == 271);
  assert(step_edit_pitch_q8(263, -1) == 256);
  assert(step_edit_pitch_q8(263, 0) == 263);
  assert(step_edit_pitch_q8(256, 12) == 512);
  assert(step_edit_pitch_q8(256, -12) == 128);
  assert(step_edit_pitch_q8(256, 2) == 287);
  assert(step_edit_pitch_q8(256, -2) == 228);
  assert(step_edit_pitch_q8(128, -1) == 128);
  assert(step_edit_pitch_q8(512, 1) == 512);
  for (unsigned index = 1; index <= 24; ++index) {
    const double cents = 1200.0 * std::log2(
      double(edit_pitch_semitones_q8[index]) / edit_pitch_semitones_q8[index - 1]);
    assert(std::abs(cents - 100.0) < 10.0);
    if (index < 24) {
      assert(step_edit_pitch_q8(edit_pitch_semitones_q8[index], 1)
        == edit_pitch_semitones_q8[index + 1]);
    }
    assert(step_edit_pitch_q8(edit_pitch_semitones_q8[index], -1)
      == edit_pitch_semitones_q8[index - 1]);
  }
  puts("PASS: Q16 note pitch and bidirectional semitone edit steps");
}
'''


def main():
    with tempfile.TemporaryDirectory(prefix="sampler-pitch-test-") as directory:
        path = pathlib.Path(directory)
        source = path / "test.cpp"
        binary = path / "test"
        source.write_text(HARNESS)
        subprocess.run(
            ["c++", "-std=c++17", "-O2", "-I", str(ROOT), str(source), "-o", str(binary)],
            check=True,
        )
        subprocess.run([str(binary)], check=True)


if __name__ == "__main__":
    main()
