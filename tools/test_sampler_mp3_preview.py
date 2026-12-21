#!/usr/bin/env python3
"""Check MP3 SD frame progression with a deterministic stand-in for the ESP Helix codec."""
import pathlib, subprocess, tempfile, sys
from test_sampler_mp3_gapless import PREAMBLE
from test_sampler_pcm_render import ROOT

src = (ROOT/'main/sampler/sampler_mp3.cpp').read_text()
app = (ROOT/'main/sampler/sampler_app.cpp').read_text()
menu = app[app.index('struct audio_beat_wav_stream_t {'):app.index('static void capture_beat_rec(', app.index('struct audio_beat_wav_stream_t {'))]
menu += (ROOT/'main/sampler/sampler_menu_beat_preview.inl').read_text()
menu += app[app.index('static bool start_menu_audio_beat(const char* path)\n{'):app.index('static void clear_menu_preview(bool keep_beat)\n{')]
assert 'return play_menu_audio_preview(path.c_str(), preview_ms);' in app
assert 'static constexpr uint32_t preview_ms = 2000;' in app
load = src[src.index('mp3_decode_result_t decode_mp3_stream_mono_48k('):src.rindex('} // namespace sampler_ns')]
storage = PREAMBLE.replace('size_t size = 0, position = 0;', """
  size_t size = 0, position = 0;
  uint32_t media_generation=1;
  bool opened = false;
  bool isOpen() const { return opened; }""").replace('struct storage_t {', """struct storage_t {
  bool fail = false;
  int opens = 0;
  size_t size=0;
  size_t getFileSize(const char*) {return size;}
  uint32_t generation=1;
  bool isMounted() const {return true;}
  uint32_t mediaGeneration() const {return generation;}
  bool beginStorage(){return true;}
  bool openReadStream(const char*,storage_read_stream_t* s){++opens;size=s->size;s->position=0;return s->opened=true;}
  void closeReadStream(storage_read_stream_t* s){s->opened=false;}""").replace(
    'size_t n = std::min(bytes', 'if(fail)return -1; size_t n = std::min(bytes')
cpp = '''#include "main/sampler/sampler_beat_preview.hpp"
#include "main/sampler/sampler_beat_trim.hpp"
#include "main/sampler/sampler_wav.hpp"
#define ARDUINO 1
#include "main/sampler/sampler_mp3.hpp"
#include "main/sampler/sampler_mp3_header.hpp"
#include <cstdlib>
#define MALLOC_CAP_SPIRAM 1
#define MALLOC_CAP_INTERNAL 2
#define heap_caps_malloc(n, caps) malloc(n)
''' + storage + r'''
struct {void delay(int){} uint32_t millis(){return 1;}} M5;
constexpr int MAX_NCHAN=2, MAX_NGRAN=2, MAX_NSAMP=576;
constexpr int ERR_MP3_INDATA_UNDERFLOW=-1, ERR_MP3_NONE=0;
using HMP3Decoder = int*;
static int live = 0, calls = 0;
HMP3Decoder MP3InitDecoder(){++live;return new int(0);}
void MP3FreeDecoder(HMP3Decoder d){--live;delete d;}
struct MP3FrameInfo {int bitsPerSample=16,nChans=1,samprate=48000,outputSamps=1152;};
static int rate=48000;
void MP3GetLastFrameInfo(HMP3Decoder,MP3FrameInfo* info){info->samprate=rate;}
int MP3Decode(HMP3Decoder d,unsigned char** p,int* left,int16_t* out,int){
  uint32_t bytes=0;
  assert(parse_mp3_frame_header(*p,&bytes,nullptr,nullptr));
  if(*left<int(bytes))return -1;
  ++calls; ++*d;
  for(int i=0;i<1152;++i) out[i]=int16_t(((*d-1)*1152+i)%65536-32768);
  *p+=bytes; *left-=bytes; return 0;
}
namespace {
''' + src[src.index('static constexpr uint32_t output_rate'):src.index('#else\nbool inspect_mp3_beat')] + load + r'''
namespace kp = kanplay_ns;
struct sampler_audio_t {static constexpr uint32_t sample_rate=48000;};
static bool synth_menu_preview_sample_active;
static bool scarce=false;
int16_t* audio_pcm_alloc(size_t bytes){return scarce && bytes>65536 ? nullptr : (int16_t*)malloc(bytes);}
uint8_t* temp_alloc(size_t n){return (uint8_t*)malloc(n);}
void draw_busy_status_dots_tick(){}
bool has_lower_suffix(const char* file, const char* suffix){return strstr(file,suffix);}
uint16_t read_source_tempo(kp::storage_read_stream_t* stream){stream->position=0;return 12000;}
constexpr uint32_t audio_beat_max_sec=20, audio_beat_max_wav_file_size=8000000;
char pending_beat_path[96];
struct { int16_t* pcm=nullptr; bool auto_trim=false; } audio_beat;
struct sampler_pool_t { static void setAudioBeatBytes(size_t){} };
size_t audio_beat_pcm_budget_bytes(){return 1920000;}
void set_audio_beat_error(const char*){}
void clear_audio_beat(){free(audio_beat.pcm);audio_beat.pcm=nullptr;}
void install_audio_beat_pcm(int16_t* pcm,uint32_t frames,uint32_t rate,const char*,const char*,
                            int repeats,bool analyze,uint16_t bpm) {
  assert(frames==120*1152 && rate==48000 && repeats==1 && analyze && bpm==12000);
  audio_beat.pcm=pcm;
}
''' + menu + app[app.index('static bool load_audio_beat_file(const char* path, const char* display_name, bool auto_trim,'):app.index('static bool ensure_sampler_sd_dirs(void)\n{')] + r'''
}
int main(int argc, char** argv){
  using namespace sampler_ns;
  kanplay_ns::storage_read_stream_t stream;
  stream.opened=true;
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
  if(argc==1) {
    struct Frame {int64_t beat=0;};
    auto& preview=menu_beat::preview;
    auto& sd=kanplay_ns::storage_sd;
    for (bool wav : {false,true}) {
      const char* path=wav ? "beat.wav" : "beat.mp3";
      auto file=stream;
      if(wav){
        auto& b=file.bytes;
        b.assign(44+2*info.frames,0);
        auto put=[&](int pos,uint32_t value){memcpy(b.data()+pos,&value,4);};
        memcpy(b.data(),"RIFF",4); put(4,b.size()-8);
        memcpy(b.data()+8,"WAVEfmt ",8); put(16,16); b[20]=1;b[22]=1;
        put(24,48000);put(28,96000);b[32]=2;b[34]=16;
        memcpy(b.data()+36,"data",4);put(40,2*info.frames);
        memcpy(b.data()+44,pcm.data(),2*info.frames); file.size=b.size();
      }
      for(bool low : {false,true}){
        scarce=low;
        preview.stream=file;
        calls=0;
        assert(start_menu_audio_beat(path));
        if (!wav) {
          assert(!calls && preview.decoding());
          for (int n=0;!preview.playing;++n) {
            assert(n<16);
            Frame quiet[32];
            beat_preview_bus.mix(quiet);
            assert(!quiet[0].beat);
            assert(preview.pump());
            if(!n)assert(calls==(low?4:8) && preview.reader->input_capacity==65536);
          }
          assert(preview.filled >= (low ? 18000u : 96000u));
        } else assert(preview.playing && preview.filled==4096);
        for(unsigned pos=0;pos<info.frames*2+4096;pos+=1024){
          Frame block[1024];
          beat_preview_bus.mix(block);
          for(unsigned j=0;j<1024;++j)
            assert(block[j].beat==int64_t(pcm[(pos+j)%info.frames])*224*256);
          assert(preview.pump());
        }
        assert(preview.ring==low && preview.complete!=low);
        preview.park();
        Frame silent[64];
        beat_preview_bus.mix(silent);
        assert(!silent[0].beat);
        uint32_t frames=0; uint16_t tempo=0; beat_trim::range_t range{};
        auto take=[&](const char* name,size_t budget){return preview.take(name,file.size,budget,frames,tempo,range);};
        assert(!take("other",1920000));
        sd.generation++;
        assert(!take(path,1920000));
        sd.generation--;
        assert(!take(path,1024));
        auto* stored=preview.pcm;
        auto* result=take(path,1920000);
        if(low) assert(!result);
        else {
          assert(stored==result && frames==info.frames && tempo==12000 && range.size()==frames);
          assert(calls==(wav?0:120));
          free(result);
        }
        preview.stop(); assert(!live && !preview.pcm);
      }
      scarce=false; calls=0;
      for (bool early : {true,false}) {
        calls=0;
        preview.stream=file;
        assert(start_menu_audio_beat(path));
        if (!early) while (!preview.complete) assert(preview.pump());
        const auto* original=preview.pcm;
        preview.park();
        const int opens=sd.opens;
        assert(load_audio_beat_file(path,"beat",true,true));
        assert(sd.opens==opens && !preview.pcm && !live);
        assert(early || audio_beat.pcm==original);
        assert(audio_beat.pcm && audio_beat.auto_trim && calls==(wav?0:120));
        assert(!memcmp(audio_beat.pcm,pcm.data(),2*info.frames));
        clear_audio_beat();
      }
    }
    preview.stream=stream;
    auto& tagged=preview.stream;
    tagged.bytes.insert(tagged.bytes.begin(),65546,0);
    memcpy(tagged.bytes.data(),"ID3",3); tagged.bytes[7]=4;
    tagged.size=tagged.bytes.size(); calls=0;
    assert(start_menu_audio_beat("tagged.mp3"));
    assert(preview.pump() && calls==8 && !preview.playing);
    assert(tagged.position==tagged.size);
    preview.stop();
    assert(!live && !tagged.opened);
    // A short MP3 starts as soon as it is complete, even below 2 seconds.
    preview.stream=stream;
    preview.stream.size=24*(480+384);
    assert(start_menu_audio_beat("short.mp3"));
    for(int i=0; !preview.playing; ++i) assert(i<10 && preview.pump());
    assert(preview.complete && preview.total==48*1152);
    preview.stop();
    // Starve the consumer, then replenish in small decoder batches.
    preview.stream=stream;
    auto& longFile=preview.stream;
    longFile.bytes.insert(longFile.bytes.end(),stream.bytes.begin(),stream.bytes.end());
    longFile.size=longFile.bytes.size();
    assert(start_menu_audio_beat("long.mp3"));
    while (!preview.playing) assert(preview.pump());
    const auto lead=preview.filled;
    std::vector<Frame> stall(lead+1);
    beat_preview_bus.mix(stall);
    assert(stall.front().beat && !stall.back().beat);
    for (int i=0; i<6; ++i) {
      assert(preview.pump());
      Frame probe[1];
      beat_preview_bus.mix(probe);
      assert(bool(probe[0].beat) == (preview.filled-lead >= 48000));
    }
    preview.stop();
    preview.stream=stream;
    assert(start_menu_audio_beat("cancel.mp3"));
    preview.stop();
    assert(!preview.decoding() && !preview.parked);
    preview.stream=stream;
    assert(start_menu_audio_beat("io.mp3"));
    sd.fail=true;
    assert(!preview.pump());
    preview.stop();
    assert(!live && !tagged.opened);
    preview.stream=stream;
    assert(start_menu_audio_beat("bad.mp3") && !preview.pump());
    preview.stop();
    assert(!live && !preview.stream.opened && !preview.pcm);
    sd.fail=false;
    int16_t* decoded=nullptr;
    uint32_t count=0;
    calls=0;
    assert(decode_mp3_stream_mono_48k(&stream,960000,1920000,&decoded,&count)==mp3_decode_result_t::ok);
    assert(calls==120 && count==info.frames && !live);
    assert(!memcmp(pcm.data(),decoded,count*sizeof(int16_t)));
    free(decoded);
    assert(decode_mp3_stream_mono_48k(&stream,960000,512,&decoded,&count)==mp3_decode_result_t::over_budget);
    assert(decode_mp3_stream_mono_48k(&stream,96000,1920000,&decoded,&count)==mp3_decode_result_t::too_long);
    // A differing decoder rate invalidates the estimate. Never expose the
    // too-small output buffer from the first pass.
    rate=44100;
    calls=0;
    assert(decode_mp3_stream_mono_48k(&stream,960000,1920000,&decoded,&count)==mp3_decode_result_t::ok);
    assert(calls==360 && count==(uint64_t(info.frames)*48000+22050)/44100 && !live);
    free(decoded);
    rate=48000;
    // A gap in the frame headers invalidates the estimate, not the rest of the file.
    stream.bytes.insert(stream.bytes.begin()+480,12,0);
    stream.size=stream.bytes.size();
    calls=0;
    assert(decode_mp3_stream_mono_48k(&stream,960000,1920000,&decoded,&count)==mp3_decode_result_t::ok);
    assert(calls==240 && count==info.frames && !live);
    assert(!memcmp(pcm.data(),decoded,count*sizeof(int16_t)));
    free(decoded);
    puts("PASS: WAV/MP3 loop, low memory, PCM handoff, early confirmation, SD errors and fallback");
  }
  puts("PASS: MP3 VBR header scan, partial reads, cancellation and complete decode with stub codec");
}
'''
with tempfile.TemporaryDirectory() as tmp:
    path=pathlib.Path(tmp)/'test.cpp'
    path.write_text(cpp)
    subprocess.run(['c++','-std=c++17','-O2','-I',str(ROOT),str(path),'-o',tmp+'/test'],check=True)
    subprocess.run([tmp+'/test',*sys.argv[1:]],check=True)
