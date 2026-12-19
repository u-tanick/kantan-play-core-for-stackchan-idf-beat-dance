// SPDX-License-Identifier: MIT
// Included by sampler_app.cpp. Only the foreground owns files and decoder
// memory. HTTP reads scalar status and renews the current preview's lease.
namespace web_beat {
enum class phase_t : uint8_t { idle, ready, buffering, playing, invalid, length, memory, io };
static std::atomic<uint32_t> id{0}, duration_ms{0}, tempo{0}, heartbeat{0};
static std::atomic<uint32_t> loop_ms{0};
static bool auto_trim = true;
static std::atomic<phase_t> phase{phase_t::idle};
static kp::storage_read_stream_t stream;
static audio_beat_wav_stream_t wav;
static mp3_preview_info_t mp3;
static mp3_reader_t* reader = nullptr;
static int16_t* pcm = nullptr;
static uint32_t total = 0, filled = 0;
// Keep only scalar metadata between Settings and Preview. SD writes and
// remounts invalidate it before any file can be changed.
static char inspected_path[256] = {};
static size_t inspected_size = 0;
static uint32_t inspected_generation = 0;

static void close_input()
{
  close_mp3_beat(reader);
  reader = nullptr;
  if (stream.isOpen()) kp::storage_sd.closeReadStream(&stream);
}

static void stop(phase_t reason = phase_t::idle)
{
  if (pcm) {
    beat_preview_bus.detach();
    while (beat_preview_bus.inUse()) M5.delay(1);
    free(pcm);
    pcm = nullptr;
  }
  close_input();
  if (reason != phase_t::ready) inspected_path[0] = 0;
  phase.store(reason);
}

static void open(const char* path, uint32_t token, bool play, bool trim = true)
{
  if (pcm) stop();
  id.store(0);
  auto_trim = trim;
  loop_ms.store(0);
  if (!play || strcmp(inspected_path,path)) { duration_ms.store(0); tempo.store(0); }
  filled = 0;
  const auto prepare = [&]() -> phase_t {
    if (!wifi_file_server_qr_active || !sampler_web_audio_path_is_in(path,"/sampler/loops")
        || !kp::storage_sd.beginStorage() || !kp::storage_sd.openReadStream(path,&stream)) return phase_t::io;
    if (stream.size > audio_beat_max_wav_file_size) return phase_t::length;
    const bool compressed = has_lower_suffix(path,".mp3");
    const bool cached = play && !strcmp(inspected_path,path)
      && inspected_size == stream.size && inspected_generation == stream.media_generation;
    if (!cached) tempo.store(read_source_tempo(&stream));
    if (!cached && compressed) {
      if (!inspect_mp3_beat(&stream,mp3)) return phase_t::invalid;
      total = mp3.frames;
    } else if (!cached) {
      if (!parse_audio_beat_wav_stream(&stream,&wav)) return phase_t::invalid;
      total = resampled_frame_count(wav.frames,wav.sample_rate,sampler_audio_t::sample_rate);
    }
    constexpr auto rate = sampler_audio_t::sample_rate;
    duration_ms.store((uint64_t(total)*1000 + rate/2)/rate);
    if (total < rate/2 || total > rate*audio_beat_max_sec) return phase_t::length;
    if (!play) {
      if (strlen(path) < sizeof(inspected_path)) {
        strcpy(inspected_path,path);
        inspected_size = stream.size;
        inspected_generation = stream.media_generation;
      } else inspected_path[0] = 0;
      return phase_t::ready;
    }
    pcm = audio_pcm_alloc(size_t(total)*sizeof(int16_t));
    if (!pcm) return phase_t::memory;
    if (compressed) {
      reader = open_mp3_beat(&stream,mp3);
      if (!reader) return phase_t::memory;
    }
    return phase_t::buffering;
  };
  const auto result = prepare();
  if (result != phase_t::buffering) stop(result);
  heartbeat.store(M5.millis());
  phase.store(result);
  id.store(token);
}

static void service()
{
  if (!pcm) return;
  if (!wifi_file_server_qr_active || int32_t(M5.millis()-heartbeat.load()) > 6000) {
    stop();
    return;
  }
  if (filled == total) return;
  if (reader) {
    if (!pump_mp3_beat(reader,&stream,mp3,pcm,filled)) { stop(phase_t::io); return; }
  } else {
    const uint32_t end = std::min(total,filled+4096u);
    if (!decode_audio_beat_wav_stream(&stream,wav,sampler_audio_t::sample_rate,pcm,end,filled)) {
      stop(phase_t::io);
      return;
    }
    filled = end;
  }
  const bool compressed = reader != nullptr;
  constexpr uint32_t rate = sampler_audio_t::sample_rate;
  const bool started = phase.load() == phase_t::playing;
  if (filled == total) {
    close_input();
    const auto range = auto_trim ? beat_trim::apply(pcm,total,rate,tempo.load())
                                 : beat_trim::range_t{0,total};
    if (range.grid_bpm100) tempo.store(range.grid_bpm100);
    loop_ms.store((uint64_t(range.size())*1000+rate/2)/rate);
    if (started) {
      beat_preview_bus.finish(range.start,range.end);
    } else {
      beat_preview_bus.start(pcm+range.start,range.size(),range.size());
    }
    phase.store(phase_t::playing);
    return;
  }
  const auto available = auto_trim ? std::min(filled,total-beat_trim::holdback(total,rate)) : filled;
  if (started) {
    beat_preview_bus.publish(available);
  } else if (available >= (compressed ? mp3_preview_start_frames(rate) : rate / 3)) {
    beat_preview_bus.start(pcm,total,available,compressed ? mp3_preview_refill_frames(rate) : 0);
    phase.store(phase_t::playing);
  }
}
} // namespace web_beat

void sampler_web_beat_status(uint32_t token, char* out, size_t capacity)
{
  using namespace web_beat;
  static constexpr const char* names[] = {
    "idle","ready","buffering","playing","invalid","length","memory","io"
  };
  const uint32_t current = id.load();
  const auto state = phase.load();
  const auto ms = duration_ms.load();
  const auto bpm = tempo.load();
  const auto loop = loop_ms.load();
  const bool match = token && current == token && id.load() == current;
  if (match) heartbeat.store(M5.millis());
  snprintf(out,capacity,"{\"id\":%u,\"state\":\"%s\",\"ms\":%u,\"bpm100\":%u,\"loopMs\":%u}",
           unsigned(match ? current : 0),match ? names[unsigned(state)] : "idle",
           unsigned(ms),unsigned(bpm),unsigned(loop));
}
