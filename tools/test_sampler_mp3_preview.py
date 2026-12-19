#!/usr/bin/env python3
"""Check MP3 SD frame progression with a deterministic stand-in for the ESP Helix codec."""
import pathlib, subprocess, tempfile, sys
from test_sampler_mp3_gapless import PREAMBLE
from test_sampler_pcm_render import ROOT

src = (ROOT/'main/sampler/sampler_mp3.cpp').read_text()
cpp = '''#include "main/sampler/sampler_mp3.hpp"
#include "main/sampler/sampler_mp3_header.hpp"
#include <cstdlib>
#define MALLOC_CAP_SPIRAM 1
#define MALLOC_CAP_INTERNAL 2
#define heap_caps_malloc(n, caps) malloc(n)
''' + PREAMBLE + r'''
struct {void delay(int){}} M5;
constexpr int MAX_NCHAN=2, MAX_NGRAN=2, MAX_NSAMP=576;
constexpr int ERR_MP3_INDATA_UNDERFLOW=-1, ERR_MP3_NONE=0;
using HMP3Decoder = int*;
static int live = 0;
HMP3Decoder MP3InitDecoder(){++live;return new int(0);}
void MP3FreeDecoder(HMP3Decoder d){--live;delete d;}
struct MP3FrameInfo {int bitsPerSample=16,nChans=1,samprate=48000,outputSamps=1152;};
static int rate=48000;
void MP3GetLastFrameInfo(HMP3Decoder,MP3FrameInfo* info){info->samprate=rate;}
int MP3Decode(HMP3Decoder d,unsigned char** p,int* left,int16_t* out,int){
  uint32_t bytes=0;
  assert(parse_mp3_frame_header(*p,&bytes,nullptr,nullptr));
  if(*left<int(bytes))return -1;
  ++*d;
  for(int i=0;i<1152;++i) out[i]=int16_t(((*d-1)*1152+i)%65536-32768);
  *p+=bytes; *left-=bytes; return 0;
}
namespace {
''' + src[src.index('static constexpr uint32_t output_rate'):src.index('#else\nbool inspect_mp3_beat')] + r'''
}
int main(int argc, char** argv){
  using namespace sampler_ns;
  kanplay_ns::storage_read_stream_t stream;
  for(int i=0;i<120;++i){
    unsigned char header[]={255,251,(unsigned char)(i%2?148:164),100};
    uint32_t bytes=0;
    assert(parse_mp3_frame_header(header,&bytes,nullptr,nullptr));
    stream.bytes.insert(stream.bytes.end(),header,header+4);
    stream.bytes.resize(stream.bytes.size()+bytes-4);
  }
  if(argc>1){
    std::ifstream file(argv[1],std::ios::binary);
    stream.bytes.assign(std::istreambuf_iterator<char>(file),{});
  }
  stream.size=stream.bytes.size();
  mp3_preview_info_t info;
  assert(inspect_mp3_beat(&stream,info) && !live);
  rate=info.source_rate;
  if(argc==1)assert(info.frames==120*1152);
  printf("rate=%d frames=%u\n",rate,info.frames);
  std::vector<int16_t> pcm(info.frames);
  for(int n=0;n<2;n++){
    auto* r=open_mp3_beat(&stream,info);
    uint32_t count=0;
    while(count<info.frames){
      auto before=count;
      assert(pump_mp3_beat(r,&stream,info,pcm.data(),count));
      assert(count>before && count-before<=8*1152*48000u/rate+1);
      assert(r->input_capacity==65536);
      if(!before)assert(stream.position==std::min<size_t>(65536,stream.size));
      if(n==0)break;
    }
    close_mp3_beat(r);
    assert(!live);
  }
  for(uint32_t i=0;i<info.frames;i++){
    uint64_t q=uint64_t(i)*rate;
    int pos=info.trim_head+q/48000;
    int64_t f=q%48000;
    int a=pos%65536-32768, b=(pos+1)%65536-32768;
    assert(pcm[i]==(a*(48000-f)+b*f)/48000);
  }
  puts("PASS: MP3 VBR header scan, partial reads, cancellation and complete decode with stub codec");
}
'''
with tempfile.TemporaryDirectory() as tmp:
    path=pathlib.Path(tmp)/'test.cpp'
    path.write_text(cpp)
    subprocess.run(['c++','-std=c++17','-O2','-I',str(ROOT),str(path),'-o',tmp+'/test'],check=True)
    subprocess.run([tmp+'/test',*sys.argv[1:]],check=True)
