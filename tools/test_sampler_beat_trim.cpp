// SPDX-License-Identifier: MIT
// c++ -std=c++17 -O2 tools/test_sampler_beat_trim.cpp -o /tmp/trim && /tmp/trim
#include "../main/sampler/sampler_beat_trim.hpp"
#include "../main/sampler/sampler_beat_preview.hpp"
#include <cassert>
#include <cstdio>
#include <fstream>
#include <vector>
using namespace sampler_ns;
using pcm_t = std::vector<int16_t>;
static void check(pcm_t raw, unsigned expected, unsigned bpm) {
  const uint32_t n=raw.size();
  pcm_t pcm=raw;
  auto range=beat_trim::apply(pcm.data(),n,48000,bpm);
  printf("frames=%u start=%u loop=%u bpm100=%u\n",n,range.start,range.size(),bpm);
  assert(range.size()==expected);
  if (expected==n) { assert(pcm==raw); return; }
  assert(n-expected<=4800 && (n-expected)*100<=n);
  const unsigned safe=n-beat_trim::holdback(n,48000);
  assert(std::equal(raw.begin(),raw.begin()+safe,pcm.begin()));
  assert(pcm[range.end-1]==pcm[range.start]);
  beat_preview_bus_t bus;
  bus.start(pcm.data(),n,safe);
  struct Frame { int64_t beat=0; };
  Frame block[128]={};
  bus.mix(block);
  bus.finish(range.start,range.end);
  std::vector<Frame> rendered(range.end-128+expected);
  bus.mix(rendered);
  for(unsigned i=0;i<expected;++i)
    assert(rendered[range.end-128+i].beat==int64_t(pcm[range.start+i])*224*256);
  bus.detach();
}
int main(int argc,char** argv) {
  pcm_t raw(192000+960);
  uint32_t seed=29;
  for (unsigned i=0;i<96000;++i) {
    seed=1664525*seed+1013904223;
    raw[240+i]=raw[96240+i]=int16_t(seed>>16);
  }
  check(raw,192000,12000);
  check(raw,192000,0);
  check(raw,raw.size(),12300);
  auto copy=raw;
  std::fill(copy.end()-720,copy.end(),24000);
  check(copy,copy.size(),0);
  copy=raw;
  copy.resize(195000);
  check(copy,copy.size(),12000);
  copy.assign(raw.size(),0);
  check(copy,copy.size(),0);
  copy=raw;
  std::reverse(copy.begin()+96240,copy.end());
  check(copy,copy.size(),0);
  // Non-identical halves with a recurring pulse and independent edge padding.
  pcm_t varying(384000+3000);
  for (int i=0;i<384000;++i) {
    seed=1664525*seed+1013904223;
    varying[1800+i]=int16_t((int(seed>>16)-32768)/8);
    if (i%24000<2400) varying[1800+i]+=16000;
  }
  check(varying,384000,0);
  check(varying,384000,12000);
  check(varying,varying.size(),12700);
  for(int i=0;i<384000;++i) {
    seed=1664525*seed+1013904223;
    varying[1800+i]=int16_t(seed>>16);
  }
  check(varying,varying.size(),0);
  if(argc>1) {
    std::ifstream in(argv[1],std::ios::binary|std::ios::ate);
    assert(in);
    pcm_t input(in.tellg()/2);
    in.seekg(0); in.read((char*)input.data(),input.size()*2);
    check(input,768000,0);
    check(input,768000,12000);
  }
  if(argc>2) {
    std::ifstream in(argv[2],std::ios::binary|std::ios::ate);
    assert(in);
    pcm_t input(in.tellg()/2);
    in.seekg(0); in.read((char*)input.data(),input.size()*2);
    const auto r=beat_trim::detect(input.data(),input.size(),48000,0);
    assert(r.grid_bpm100==13200 && r.start==3081);
    check(input,1396364,0);
    check(input,1396364,13200);
  }
}
