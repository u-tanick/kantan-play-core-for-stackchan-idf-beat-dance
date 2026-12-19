// SPDX-License-Identifier: MIT
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace sampler_ns::beat_key {
struct result_t {
  int8_t key = -1;
  bool minor = false;
};

// All storage is transient. The foreground supplies a single PSRAM workspace.
struct analyser_t {
  static constexpr int points = 1536;
  static constexpr int first = 33, last = 96;
  float samples[points], hann[points], coeff[last - first + 1];
  float chroma[12], bass[12], downbeats[12];
  unsigned voiced, pitched;
  int first_bass;

  // Locate the rising edge of a strong recurring kick. Only rotate the
  // analysis windows, never move the playback boundary or modify the PCM.
  static uint32_t pulse_offset(const int16_t* pcm, uint32_t frames, unsigned beats) {
    if (beats < 8) return 0;
    constexpr unsigned bins = 32;
    float energy[bins] = {};
    for (unsigned beat = 0; beat < beats; ++beat) {
      const uint32_t start = uint64_t(frames) * beat / beats;
      const uint32_t end = uint64_t(frames) * (beat + 1) / beats;
      for (unsigned i = 0; i < bins; ++i) {
        const uint32_t stop = start + (end - start) * (i + 1) / bins;
        for (uint32_t pos = start + (end - start) * i / bins; pos < stop; pos += 31) {
          const float sample = pcm[pos];
          energy[i] += sample * sample;
        }
      }
    }
    float mean = 0;
    unsigned peak = 0;
    for (unsigned i = 0; i < bins; ++i) {
      mean += energy[i] / bins;
      if (energy[i] > energy[peak]) peak = i;
    }
    if (energy[peak] <= 3 * mean) return 0;
    for (unsigned i = 0; i < bins && energy[(peak + bins - 1) % bins] > mean; ++i)
      peak = (peak + bins - 1) % bins;
    return uint64_t(frames) * peak / (beats * bins);
  }

  float measure(const int16_t* pcm, uint32_t frames, uint32_t start, unsigned stride) {
    float mean = 0;
    for (int i = 0; i < points; ++i) {
      int32_t sum = 0;
      for (unsigned j = 0; j < stride; ++j) {
        sum += pcm[start++];
        if (start == frames) start = 0;
      }
      samples[i] = float(sum) / stride;
      mean += samples[i];
    }
    mean /= points;
    float energy = 0;
    for (int i = 0; i < points; ++i) {
      samples[i] = (samples[i] - mean) * hann[i];
      energy += samples[i] * samples[i];
    }
    return energy;
  }

  float amplitude(int note) const {
    const float c = coeff[note - first];
    float prev = 0, prev2 = 0;
    for (float value : samples) {
      const float next = value + c * prev - prev2;
      prev2 = prev;
      prev = next;
    }
    return sqrtf(std::max(0.f, prev * prev + prev2 * prev2 - c * prev * prev2));
  }

  void harmony_window() {
    // Give the edge notes real neighbours. A broad kick spectrum must not
    // accumulate as a strong C simply because the bank starts there.
    float amp[62];
    float sum = 0, peak = 0;
    for (int i = 0; i < 62; ++i) {
      amp[i] = amplitude(i + 35);
      sum += amp[i];
      peak = std::max(peak, amp[i]);
    }
    const float mean = sum / 62;
    if (mean <= 0 || peak < 1.55f * mean) return;
    float local[12] = {};
    float total = 0;
    for (int i = 1; i <= 60; ++i) {
      const int note = i + 35;
      const float adjacent = std::max(amp[i - 1], amp[i + 1]);
      const float excess = std::max(0.f, amp[i] - .70f * adjacent - .255f * mean);
      const float weight = note < 48 ? .125f : note < 60 ? .25f : 1.f;
      local[note % 12] += excess * weight;
      total += excess * weight;
    }
    if (total <= 0) return;
    for (int k = 0; k < 12; ++k) chroma[k] += local[k] / total;
    ++voiced;
  }

  void bass_window(float energy, unsigned beat) {
    // Require a narrow bass peak and its octave. Ignore weak, noisy or
    // upper-register windows rather than voting for their loudest bin.
    float peak = 0;
    int note = first;
    for (int n = first; n <= 58; ++n) {
      const float a = amplitude(n);
      if (a > peak) {
        peak = a;
        note = n;
      }
    }
    if (peak * peak < energy * (points / 3) * .12f || amplitude(note + 12) < peak * .15f) return;
    const int k = note % 12;
    if (first_bass < 0) first_bass = k;
    ++bass[k];
    if (beat % 4 == 0) ++downbeats[k];
    ++pitched;
  }

  result_t decide(unsigned probes) const {
    if (voiced < 3) return {};
    float best = 0, second = 0;
    int root = -1, distinct = 0;
    for (int k = 0; k < 12; ++k) {
      if (!bass[k]) continue;
      ++distinct;
      const float vote = bass[k] + downbeats[k] + (k == first_bass ? 1.f : 0.f);
      if (vote > best) {
        second = best;
        best = vote;
        root = k;
      } else
        second = std::max(second, vote);
    }
    // A single repeating drum or a moving chord progression should not
    // select a minor mode. A flat seventh alone is also compatible with major.
    if (probes >= 8 && pitched * 4 >= probes * 3 && distinct >= 2 && distinct <= 3 && root >= 0 &&
        chroma[root] >= voiced * .08f && best >= second * 1.2f && bass[root] * 3 >= pitched &&
        downbeats[root] >= 2) {
      const float m3 = chroma[(root + 3) % 12], M3 = chroma[(root + 4) % 12];
      const bool minor_colour = bass[(root + 10) % 12] >= 2 || bass[(root + 3) % 12] >= 2;
      if (minor_colour && m3 >= voiced * .08f && m3 > 2 * M3) return {int8_t(root), true};
      if (M3 >= voiced * .08f && M3 > 2 * m3) return {int8_t(root), false};
      return {};
    }

    // Compare all 12 major and 12 minor triads. Combine each relative pair
    // in the major layout. Products penalize missing thirds and fifths.
    best = second = 0;
    int key = -1;
    for (int k = 0; k < 12; ++k) {
      const float major = chroma[k] * chroma[(k + 4) % 12] * chroma[(k + 7) % 12];
      const float minor = chroma[(k + 9) % 12] * chroma[k] * chroma[(k + 4) % 12];
      const float score = major + minor;
      if (score > best) {
        second = best;
        best = score;
        key = k;
      } else
        second = std::max(second, score);
    }
    if (best < .003f * voiced * voiced * voiced || best < second * 1.20f) return {};
    return {int8_t(key), false};
  }

  result_t analyse(const int16_t* pcm, uint32_t frames, uint32_t rate, void (*tick)(),
                   uint16_t bpm100 = 0) {
    if (!pcm || rate < 8000 || rate > 48000 || frames < rate / 2) return {};
    const uint32_t stride = rate / 8000, span = points * stride;
    if (frames < span) return {};
    std::fill_n(chroma, 12, 0.f);
    std::fill_n(bass, 12, 0.f);
    std::fill_n(downbeats, 12, 0.f);
    voiced = pitched = 0;
    first_bass = -1;
    constexpr float pi2 = 6.28318530718f;
    for (int i = 0; i < points; ++i) hann[i] = .5f - .5f * cosf(pi2 * i / (points - 1));
    for (int n = first; n <= last; ++n)
      coeff[n - first] = 2 * cosf(pi2 * 440.f * powf(2.f, (n - 69) / 12.f) * stride / rate);
    // Prefer a tagged tempo consistent with whole 4/4 bars. Otherwise
    // estimate a power-of-two beat count near 120 BPM. Probe offbeats in
    // up to four bars so the kick transient does not vote for the tonic.
    unsigned beats = 1;
    while (beats < 64 && uint64_t(frames) * 24 > uint64_t(rate) * beats * 17) beats *= 2;
    if (bpm100) {
      const float count = float(frames) * bpm100 / (6000.f * rate);
      const unsigned rounded = unsigned(count + .5f);
      if (rounded >= 4 && rounded % 4 == 0 && fabsf(count - rounded) < .15f) beats = rounded;
    }
    const uint32_t offset = pulse_offset(pcm, frames, beats);
    // Stratify with a non-repeating phase so regular kick hits don't
    // dominate a grid of equally spaced windows.
    for (unsigned i = 0; i < 17; ++i) {
      const float phase = .5f + i * .618034f;
      const uint32_t start = uint32_t((i + phase - floorf(phase)) * (frames - span) / 17);
      if (measure(pcm, frames, (start + offset) % frames, stride) >= points * 160.f * 160.f)
        harmony_window();
      if (tick) tick();
    }
    if (voiced < 3) return {};
    const unsigned probes = beats >= 8 ? std::min(beats, 16u) : 0;
    for (unsigned i = 0; i < probes; ++i) {
      const unsigned beat = (i / 4) * (beats / 4 - 1) / (probes / 4 - 1) * 4 + i % 4;
      const uint32_t start =
          std::min(frames - span, uint32_t(uint64_t(frames) * (beat * 2 + 1) / (beats * 2)));
      const float energy = measure(pcm, frames, (start + offset) % frames, stride);
      if (energy >= points * 160.f * 160.f) bass_window(energy, beat);
      if (tick) tick();
    }
    return decide(probes);
  }
};
}  // namespace sampler_ns::beat_key
