#!/usr/bin/env python3
"""Run the firmware's progressive WAV decoder, mixer and lifetime logic on a fake SD."""
from pathlib import Path
from tempfile import TemporaryDirectory
from subprocess import run
from test_sampler_audio_beat_stream import PREAMBLE, HARNESS
from test_sampler_pcm_render import ROOT, function

source = (ROOT / 'main/sampler/sampler_app.cpp').read_text()
wav = source[source.index('struct audio_beat_wav_stream_t {'):source.index('static bool read_audio_beat_stream_bytes(')]
for signature in ['static bool read_audio_beat_stream_bytes(', 'static bool parse_audio_beat_wav_stream(',
                  'static bool decode_audio_beat_wav_stream(']:
    wav += function(source, signature) + '\n'
preamble = PREAMBLE.replace('size_t max_read = 0;', '''
  size_t max_read = 0;
  bool opened = false;
  uint32_t media_generation = 1;
  bool isOpen() const {return opened;}''').replace('struct storage_t {','''struct storage_t {
  bool fail = false;
  bool beginStorage(){return true;}
  bool openReadStream(const char*,storage_read_stream_t* s){s->position=0;return s->opened=true;}
  void closeReadStream(storage_read_stream_t* s){s->opened=false;}''').replace(
    'stream->max_read =', 'if (fail) return -1; stream->max_read =')
extra = r'''
struct sampler_audio_t { static constexpr uint32_t sample_rate=48000; };
struct {uint32_t now=0; uint32_t millis(){return now;} void delay(int){} } M5;
bool wifi_file_server_qr_active=true;
bool sampler_web_audio_path_is_in(const char*,const char*){return true;}
bool has_lower_suffix(const char* path,const char*){return strstr(path,".mp3");}
constexpr size_t audio_beat_max_wav_file_size=8000000;
constexpr unsigned audio_beat_max_sec=20;
uint16_t read_source_tempo(kp::storage_read_stream_t*){return 12000;}
int16_t* audio_pcm_alloc(size_t n){return (int16_t*)malloc(n);}
struct mp3_reader_t {};
static uint32_t mp3_length=192000;
bool inspect_mp3_beat(kp::storage_read_stream_t*,mp3_preview_info_t& info){info.frames=mp3_length;return true;}
mp3_reader_t* open_mp3_beat(kp::storage_read_stream_t*,const mp3_preview_info_t&){return new mp3_reader_t;}
bool pump_mp3_beat(mp3_reader_t*,kp::storage_read_stream_t*,const mp3_preview_info_t& info,int16_t* output,uint32_t& filled){
  auto end=std::min(info.frames,filled+12000);
  while(filled<end) output[filled++]=123;
  return true;
}
void close_mp3_beat(mp3_reader_t* ptr){delete ptr;}
#include "main/sampler/sampler_web_beat_preview.inl"
'''
test = HARNESS.split('  audio_beat_wav_stream_t info;')[0].replace(
    'kp::storage_read_stream_t stream;', 'auto& stream=web_beat::stream;') + r'''
  using namespace web_beat;
  const char* path="/sampler/loops/test.wav";
  web_beat::open(path,1,false);
  assert(!pcm && !stream.isOpen() && duration_ms==20000);
  web_beat::open(path,2,true);
  assert(stream.position==0);
  for(int i=0;i<4;i++)service();
  assert(phase==phase_t::playing && filled<total && stream.position<stream.size);
  struct Frame { int64_t beat=0; };
  std::vector<Frame> first(filled+1);
  beat_preview_bus.mix(first);
  assert(first.front().beat!=0 && first.back().beat==0);
  while(filled<total)service();
  assert(!stream.isOpen() && pcm);
  pcm[0]=55; pcm[total-1]=77;
  std::vector<Frame> next(total-16384+1);
  beat_preview_bus.mix(next);
  assert(next[next.size()-2].beat==77*224*256 && next.back().beat==55*224*256);
  char status[112];
  M5.now=5000; sampler_web_beat_status(2,status,sizeof(status));
  M5.now=8000; service(); assert(pcm);
  sampler_web_beat_status(99,status,sizeof(status));
  M5.now=11001; service(); assert(!pcm && !stream.isOpen());
  for(int i=0;i<40;i++){
    web_beat::open(path,3,true); service(); stop(); stop();
    assert(!pcm && !stream.isOpen());
  }
  web_beat::open(path,4,true); kp::storage_sd.fail=true; service();
  assert(!pcm && !stream.isOpen() && phase==phase_t::io);
  kp::storage_sd.fail=false;
  web_beat::open(path,5,true); wifi_file_server_qr_active=false; service();
  assert(!pcm && !stream.isOpen());
  wifi_file_server_qr_active=true;
  web_beat::open("test.mp3",6,true);
  for(int i=0;i<7;i++) service();
  assert(phase==phase_t::buffering);
  service();
  assert(filled==96000 && phase==phase_t::playing);
  std::vector<Frame> starve(filled+1);
  beat_preview_bus.mix(starve);
  assert(starve.front().beat && !starve.back().beat);
  Frame probe[1]={};
  for(int i=0;i<3;i++){service();beat_preview_bus.mix(probe);assert(!probe[0].beat);}
  service();beat_preview_bus.mix(probe);assert(probe[0].beat);
  stop();
  assert(!reader && !pcm && !stream.isOpen());
  mp3_length=24000;
  web_beat::open("test.mp3",7,true);
  service(); service();
  assert(phase==phase_t::playing && !reader && !stream.isOpen());
  stop();
  puts("PASS: MP3 2s prebuffer, 1s recovery, short files and cancellation");
  puts("PASS: prebuffer, starvation, wrap, heartbeat, cancellation, SD failure, editor exit");
}
'''
with TemporaryDirectory() as tmp:
    cpp = Path(tmp)/'check.cpp'
    cpp.write_text('#include "main/sampler/sampler_beat_trim.hpp"\n#include "main/sampler/sampler_beat_preview.hpp"\n#include "main/sampler/sampler_mp3.hpp"\n'+preamble+wav+extra+test)
    run(['c++','-std=c++17','-O2','-I',str(ROOT),str(cpp),'-o',tmp+'/check'],check=True)
    run([tmp+'/check'],check=True)
