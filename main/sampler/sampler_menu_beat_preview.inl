// SPDX-License-Identifier: MIT
// Included by sampler_app.cpp. SD, decoder and allocation stay on the foreground
// task. I2S sees only published samples. Low-memory previews use a ring.
namespace menu_beat {
constexpr uint32_t rate = sampler_audio_t::sample_rate;
constexpr uint32_t min_capacity = 32768;
constexpr uint32_t max_frames = rate * audio_beat_max_sec;

struct preview_t {
  kp::storage_read_stream_t stream;
  audio_beat_wav_stream_t wav;
  mp3_preview_info_t mp3;
  mp3_reader_t* reader = nullptr;
  int16_t* pcm = nullptr;
  uint32_t total = 0, filled = 0, base = 0, generation = 0;
  uint32_t capacity = min_capacity;
  size_t bytes = 0;
  uint16_t bpm = 0;
  beat_trim::range_t range{};
  char path[sizeof(pending_beat_path)] = {};
  bool compressed = false, playing = false, parked = false;
  bool prepared = false, ring = true, complete = false;

  void detach() {
    if (!playing) return;
    beat_preview_bus.detach();
    while (beat_preview_bus.inUse()) M5.delay(1);
    playing = false;
  }
  void close_input() {
    close_mp3_beat(reader);
    reader = nullptr;
    if (stream.isOpen()) kp::storage_sd.closeReadStream(&stream);
  }
  void stop() {
    detach();
    close_input();
    free(pcm);
    *this = {};
  }
  void park() {
    if (prepared && ring) { stop(); return; }
    detach();
    parked = pcm || stream.isOpen();
  }
  bool valid() const {
    return kp::storage_sd.isMounted() && kp::storage_sd.mediaGeneration() == generation;
  }
  bool decoding() const { return compressed && !parked && !complete && stream.isOpen(); }

  bool prepare_mp3() {
    // Probe before enabling I2S: a full-file header walk while playing
    // previously drained the first ~96 ms of decoded audio.
    bpm = read_source_tempo(&stream);
    if (!inspect_mp3_beat(&stream, mp3) || !mp3.verified_source_frames) return false;
    total = mp3.frames;
    if (total < rate/2 || total > max_frames) return false;
    reader = open_mp3_beat(&stream, mp3);
    if (!reader) return false;
    pcm = audio_pcm_alloc(size_t(total) * sizeof(int16_t));
    ring = !pcm;
    if (ring) {
      if (parked) return false;
      for (capacity = 131072; capacity >= min_capacity; capacity /= 2) {
        if (capacity >= total) continue;
        pcm = audio_pcm_alloc(size_t(capacity) * sizeof(int16_t));
        if (pcm) break;
      }
    }
    prepared = pcm != nullptr;
    return prepared;
  }

  void prepare_wav() {
    bpm = read_source_tempo(&stream);
    prepared = true;
    if (total == capacity) {
      detach();
      ring = false;
    } else if (auto* full = audio_pcm_alloc(size_t(total) * sizeof(int16_t))) {
      memcpy(full, pcm, size_t(filled) * sizeof(int16_t));
      detach();
      free(pcm);
      pcm = full;
      ring = false;
    }
  }

  bool pump() {
    if (!valid()) return false;
    if (complete) return true;
    if (compressed && !prepared && !prepare_mp3()) return false;
    // At 8 kHz a single MPEG frame expands to at most 3456 PCM samples.
    // Reserve space for the entire batch and final rounding before writing.
    const unsigned passes = ring && capacity == min_capacity ? 4 : 8;
    const uint32_t max_batch = compressed ? passes * 3456u + 8 : 4096u;
    if (prepared && ring) {
      if (parked) return false;
      const uint32_t consumed = playing ? beat_preview_bus.consumedFrames() : 0;
      if (base + filled - consumed > capacity - max_batch) return true;
    }
    const uint32_t mask = ring ? capacity - 1 : UINT32_MAX;
    bool done = false;
    if (compressed) {
      if (!pump_mp3_beat(reader, &stream, mp3, pcm, filled, done, base, mask, passes)) return false;
    } else {
      const uint32_t end = std::min(total, filled + 4096u);
      if (!decode_audio_beat_wav_stream(&stream, wav, rate, pcm, end, filled, base, mask)) return false;
      filled = end;
      done = filled == total;
    }
    if (!prepared && (filled >= capacity/2 || done)) prepare_wav();
    if (!filled) return true;
    if (ring) {
      const uint32_t ready = base + filled;
      const uint32_t threshold = compressed
        ? std::min(mp3_preview_start_frames(rate), capacity - max_batch) : 1;
      if (!parked && !playing && ready >= threshold) {
        const uint32_t refill = compressed
          ? std::min(mp3_preview_refill_frames(rate), threshold) : rate/16;
        beat_preview_bus.start(pcm, 0, ready, refill, capacity - 1);
        playing = true;
      } else if (playing) beat_preview_bus.publish(ready);
      if (done) {
        base += total;
        filled = 0;
        if (compressed) {
          close_mp3_beat(reader);
          reader = open_mp3_beat(&stream, mp3);
          if (!reader) return false;
        }
      }
      return true;
    }

    const uint32_t safe = std::min(filled, total - beat_trim::holdback(total, rate));
    if (done) {
      close_input();
      range = beat_trim::apply(pcm, total, rate, bpm);
      complete = true;
      if (playing) beat_preview_bus.finish(range.start, range.end);
      else if (!parked) {
        beat_preview_bus.start(pcm + range.start, range.size(), range.size());
        playing = true;
      }
    } else if (playing) {
      beat_preview_bus.publish(safe);
    } else if (!parked && (!compressed || safe >= mp3_preview_start_frames(rate))) {
      beat_preview_bus.start(pcm, total, safe, compressed ? mp3_preview_refill_frames(rate) : rate/16,
                             UINT32_MAX, compressed ? 0 : beat_preview_bus.consumedFrames());
      playing = true;
    }
    return true;
  }

  bool start(const char* file) {
    if (!kp::storage_sd.beginStorage() || !kp::storage_sd.openReadStream(file, &stream)) return false;
    generation = stream.media_generation;
    bytes = stream.size;
    if (bytes <= 4 || bytes > audio_beat_max_wav_file_size) return false;
    if (strlen(file) < sizeof(path)) strcpy(path, file);
    compressed = has_lower_suffix(file, ".mp3");
    // Return to the input loop before the MP3 probe so Stop is visible.
    if (compressed) return true;
    if (!parse_audio_beat_wav_stream(&stream, &wav)) return false;
    total = resampled_frame_count(wav.frames, wav.sample_rate, rate);
    if (total < rate/2 || total > max_frames) return false;
    pcm = audio_pcm_alloc(capacity * sizeof(int16_t));
    return pcm && pump();
  }

  // Transfer ownership only on a matching, complete and validated import.
  int16_t* take(const char* file, size_t size, size_t budget, uint32_t& frames,
                uint16_t& tempo, beat_trim::range_t& trim) {
    if (!parked || !valid() || size != bytes || !path[0] || strcmp(file, path)) return nullptr;
    unsigned batches = 0;
    while (!complete) {
      if (!pump() || (prepared && (ring || size_t(total) * sizeof(int16_t) > budget))) return nullptr;
      draw_busy_status_dots_tick();
      if (++batches % 16 == 0) M5.delay(1);
    }
    if (!valid() || size_t(total) * sizeof(int16_t) > budget) return nullptr;
    frames = total;
    tempo = bpm;
    trim = range;
    auto* result = pcm;
    pcm = nullptr;
    return result;
  }
};
static preview_t preview;
} // namespace menu_beat
