// SPDX-License-Identifier: MIT
#pragma once
#include <algorithm>
#include <cstdint>
#include <cstdlib>

namespace sampler_ns::beat_trim {
struct range_t {
  uint32_t start, end;
  uint16_t grid_bpm100 = 0;
  uint32_t size() const { return end - start; }
};
inline uint32_t allowance(uint32_t n, uint32_t rate) {
  return std::min(n/100, rate/10);
}
// Never publish a possible seam to I2S until analysis is complete.
inline uint32_t holdback(uint32_t n, uint32_t rate) {
  return allowance(n,rate) + rate/500;
}

// Symmetric normalized correlation also penalizes large differences in level.
// Probe distributed windows instead of allocating another waveform in PSRAM.
inline float similarity(const int16_t* p, uint32_t begin, uint32_t count,
                        uint32_t lag, uint32_t probes) {
  int64_t dot = 0, energy = 0;
  const uint32_t step = std::max<uint32_t>(1,count/probes);
  for (uint32_t i=begin; i<begin+count; i+=step) {
    const int32_t a=p[i]/8, b=p[i+lag]/8;
    dot += a*b;
    energy += a*a+b*b;
  }
  return energy > int64_t(probes)*512 ? float(2*dot)/float(energy) : 0;
}

// Only shorten a demonstrably repeated phrase. A tempo tag alone cannot
// distinguish a pickup, a deliberate rest or an unrelated tail.
inline range_t repeat_range(const int16_t* p, uint32_t n, uint32_t rate, uint16_t bpm100) {
  const range_t original{0,n};
  if (!p || rate<8000 || n<rate/2) return original;
  const uint32_t budget=allowance(n,rate);
  const uint32_t low=(n-budget+1)/2, high=n/2;
  const uint32_t margin=budget+rate/500;
  const uint32_t span=low-2*margin;
  uint32_t lag=high;
  float best=0;
  const auto score = [&](uint32_t d, uint32_t probes) {
    return similarity(p,margin,span,d,probes);
  };
  // Search downwards to prefer the unchanged length on ties.
  for (uint32_t d=high; d>=low; d-=4) {
    const float s=score(d,160);
    if (s>best) { best=s; lag=d; }
  }
  const uint32_t center=lag;
  best=0;
  for (uint32_t d=std::max(low,center-5); d<=std::min(high,center+5); ++d) {
    const float s=score(d,2048);
    if (s>best) { best=s; lag=d; }
  }
  if (best<0.78f || best-score(high,2048)<0.08f) return original;
  // Require agreement across the phrase, not a single matching hit.
  for (uint32_t q=0;q<4;++q) {
    if (similarity(p,margin+span*q/4,span/4,lag,384)<0.60f) return original;
  }
  uint32_t length=2*lag;
  if (bpm100) {
    const uint64_t unit=uint64_t(rate)*6000;
    const auto beats=(uint64_t(length)*bpm100+unit/2)/unit;
    const auto tagged=(beats*unit+bpm100/2)/bpm100;
    if (!beats || tagged>n || tagged<n-budget || std::abs(int64_t(tagged)-length)>rate/500) return original;
    length=uint32_t(tagged);
  }
  if (length<rate/2 || n-length<rate/500 || n-length>budget) return original;
  // Retain transients and refuse to discard audible material. Leave a
  // short pre-roll so that the first attack isn't clipped.
  const auto excess=n-length;
  uint32_t head=0, tail=0;
  while (head<excess && std::abs(int(p[head]))<512) ++head;
  while (tail<excess && std::abs(int(p[n-1-tail]))<512) ++tail;
  if (head+tail+rate/1000<excess) return original;
  const uint32_t start=head>rate/4000 ? head-rate/4000 : 0;
  return {start,start+length};
}

// A changing arrangement may share a beat grid without repeating either
// half verbatim. Measure each quiet edge independently, then require both
// a plausible 4/4 grid and rhythmic evidence before removing any samples.
inline range_t grid_range(const int16_t* p, uint32_t n, uint32_t rate, uint16_t tag) {
  const range_t original{0,n};
  const uint32_t budget=allowance(n,rate);
  uint32_t head=0, tail=0;
  while (head<=budget && std::abs(int(p[head]))<512) ++head;
  while (tail<=budget && std::abs(int(p[n-1-tail]))<512) ++tail;
  if (head+tail<rate/500 || head+tail>budget+rate/250) return original;
  const uint32_t active=n-head-tail;
  // With no tag choose the power-of-two bar count in 80–159 BPM.
  const uint64_t bar=uint64_t(rate)*24000;
  uint32_t bars=1, bpm=tag;
  if (tag) {
    bars=(uint64_t(active)*tag+bar/2)/bar;
    if (!bars) return original;
  } else {
    while (bars<64 && bar*bars<uint64_t(active)*8000) bars*=2;
    bpm=uint32_t((bar*bars+50*active)/(100*active))*100;
    if (bpm<8000 || bpm>16000) return original;
  }
  const uint32_t length=(bar*bars+bpm/2)/bpm;
  if (length<rate/2 || length>n-rate/500 || length<n-budget ||
      length+rate/2000<active || length>active+rate/250) return original;
  const uint32_t start=std::min(n-length,head>rate/4000 ? head-rate/4000 : 0);
  if (n-start-length>tail+rate/2000) return original;
  // Compare beat-aligned offsets against nearby off-grid offsets to
  // reject sustained notes, arbitrary silence and accidental integer BPM.
  const uint32_t delta=rate*3/100;
  for (uint32_t beats=1; beats<=bars*2; beats*=2) {
    const uint32_t lag=(uint64_t(rate)*6000*beats+bpm/2)/bpm;
    const uint32_t span=active-lag-delta*2;
    const auto corr=[&](uint32_t d){return similarity(p,head+delta,span,d,4096);};
    const float peak=corr(lag);
    if (peak>=0.32f && peak>std::max(corr(lag-delta),corr(lag+delta))+0.18f)
      return {start,start+length,uint16_t(bpm)};
  }
  return original;
}

inline range_t detect(const int16_t* p, uint32_t n, uint32_t rate, uint16_t bpm100) {
  if (!p || rate<8000 || n<rate/2) return {0,n};
  const auto grid=grid_range(p,n,rate,bpm100);
  if (grid.size()!=n) return grid;
  return repeat_range(p,n,rate,bpm100);
}

// Blend into the pre-roll leading up to the new start. Only the unpublished
// tail changes, so playback can continue during foreground analysis.
inline range_t apply(int16_t* p,uint32_t n,uint32_t rate,uint16_t bpm100) {
  const auto r=detect(p,n,rate,bpm100);
  if (r.size()==n) return r;
  const int fade=rate/500;
  for (int i=0;i<fade;++i) {
    const int at=int(r.end)-fade+i;
    const int incoming=std::max(0,int(r.start)-fade+1+i);
    p[at]=int16_t((int(p[at])*(fade-1-i)+int(p[incoming])*(i+1))/fade);
  }
  return r;
}
}
