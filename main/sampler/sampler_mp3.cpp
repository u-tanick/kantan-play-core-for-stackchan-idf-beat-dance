// SPDX-License-Identifier: MIT
// Copyright (c) 2026 InstaChord Corp.

#if defined(KANPLAY_SAMPLER)

#include "sampler_mp3.hpp"
#include "sampler_mp3_header.hpp"
#include <new>
#include "../file_manage.hpp"

#include <algorithm>
#include <stdlib.h>

#if defined(ARDUINO)
#include <M5Unified.h>
#include <esp_heap_caps.h>
#include <mp3dec.h>
#endif

namespace sampler_ns {

#if defined(ARDUINO)
namespace {

static constexpr uint32_t output_rate = 48000;
static constexpr size_t decoder_samples = MAX_NCHAN * MAX_NGRAN * MAX_NSAMP;
static constexpr size_t stream_input_bytes = 16 * 1024;

struct mp3_scan_t {
  uint64_t source_frames = 0;
  uint32_t source_rate = 0;
  uint32_t decoded_frames = 0;
};

struct mp3_gapless_t {
  uint32_t delay = 0;
  uint32_t padding = 0;
  uint32_t declared_frames = 0;
  uint32_t samples_per_frame = 0;
  bool valid = false;
};

static uint32_t mp3_be32(const uint8_t* p)
{
  return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16)
       | ((uint32_t)p[2] << 8) | p[3];
}

// LAME stores encoder delay and end padding in the first Xing/Info frame.
// The decoded frame count alone includes both, creating a short silence at
// the wrap even when the authored audio is exactly loopable.
static mp3_gapless_t parse_mp3_gapless(uint8_t* head, size_t count)
{
  mp3_gapless_t info;
  const int sync = MP3FindSyncWord(head, (int)count);
  if (sync < 0 || (size_t)sync + 4 >= count) { return info; }
  const uint8_t* frame = head + sync;
  const uint8_t version = (frame[1] >> 3) & 3u;
  if (version == 1 || ((frame[1] >> 1) & 3u) != 1) { return info; }
  info.samples_per_frame = version == 3 ? 1152u : 576u;
  const bool mono = (frame[3] >> 6) == 3u;
  const size_t side_bytes = version == 3 ? (mono ? 17u : 32u) : (mono ? 9u : 17u);
  const size_t xing = (size_t)sync + 4u + ((frame[1] & 1u) ? 0u : 2u) + side_bytes;
  if (xing + 8u >= count
   || (memcmp(head + xing, "Xing", 4) && memcmp(head + xing, "Info", 4))) {
    return info;
  }
  const uint32_t flags = mp3_be32(head + xing + 4u);
  size_t tag = xing + 8u;
  if (flags & 1u) {
    if (tag + 4u > count) { return info; }
    info.declared_frames = mp3_be32(head + tag);
    tag += 4u;
  }
  if (flags & 2u) { tag += 4u; }
  if (flags & 4u) { tag += 100u; }
  if (flags & 8u) { tag += 4u; }
  if (tag + 24u > count || memcmp(head + tag, "LAME", 4)) { return info; }
  info.delay = ((uint32_t)head[tag + 21u] << 4) | (head[tag + 22u] >> 4);
  info.padding = ((uint32_t)(head[tag + 22u] & 15u) << 8) | head[tag + 23u];
  info.valid = info.declared_frames != 0 && info.delay < 4096u
            && info.padding < 4096u;
  return info;
}

static bool mp3_audio_offset(kanplay_ns::storage_read_stream_t* stream, size_t& pos)
{
  auto& sd = kanplay_ns::storage_sd;
  uint8_t id[10];
  if (!sd.seekStream(stream,0) || sd.readStream(stream,id,sizeof(id)) != sizeof(id)) return false;
  pos = 0;
  if (!memcmp(id,"ID3",3)) {
    if ((id[6]|id[7]|id[8]|id[9]) & 128) return false;
    pos = 10 + (id[6]<<21) + (id[7]<<14) + (id[8]<<7) + id[9] + ((id[5]&16)?10:0);
  }
  return pos + 4 <= stream->size;
}

static mp3_gapless_t read_mp3_gapless(kanplay_ns::storage_read_stream_t* stream)
{
  size_t offset;
  if (!mp3_audio_offset(stream, offset) || offset + 192u >= stream->size
      || !kanplay_ns::storage_sd.seekStream(stream, offset)) return {};
  uint8_t head[1024];
  const size_t count = std::min<size_t>(sizeof(head), stream->size - offset);
  if (kanplay_ns::storage_sd.readStream(stream, head, count) != (int)count) return {};
  return parse_mp3_gapless(head, count);
}

static bool scan_mp3(const uint8_t* data, size_t size, mp3_scan_t* scan)
{
  HMP3Decoder decoder = MP3InitDecoder();
  int16_t* scratch = (int16_t*)heap_caps_malloc(decoder_samples * sizeof(int16_t), MALLOC_CAP_INTERNAL);
  if (!decoder || !scratch) {
    if (decoder) { MP3FreeDecoder(decoder); }
    free(scratch);
    return false;
  }

  unsigned char* cursor = const_cast<unsigned char*>(data);
  int remaining = (int)std::min<size_t>(size, INT32_MAX);
  while (remaining > 4) {
    int offset = MP3FindSyncWord(cursor, remaining);
    if (offset < 0) { break; }
    cursor += offset;
    remaining -= offset;
    int before = remaining;
    int result = MP3Decode(decoder, &cursor, &remaining, scratch, 0);
    if (result == ERR_MP3_NONE) {
      MP3FrameInfo info = {};
      MP3GetLastFrameInfo(decoder, &info);
      if (info.bitsPerSample != 16 || info.nChans < 1 || info.nChans > 2
       || info.samprate < 8000 || info.samprate > 48000 || info.outputSamps <= 0
       || info.outputSamps > (int)decoder_samples || info.outputSamps % info.nChans != 0) {
        MP3FreeDecoder(decoder);
        free(scratch);
        return false;
      }
      if (scan->source_rate == 0) { scan->source_rate = (uint32_t)info.samprate; }
      if (scan->source_rate != (uint32_t)info.samprate) {
        MP3FreeDecoder(decoder);
        free(scratch);
        return false;
      }
      scan->source_frames += (uint32_t)(info.outputSamps / info.nChans);
      ++scan->decoded_frames;
    }
    if (remaining >= before) {
      ++cursor;
      --remaining;
    }
  }

  MP3FreeDecoder(decoder);
  free(scratch);
  return scan->decoded_frames != 0 && scan->source_frames > 1 && scan->source_rate != 0;
}

static inline int16_t mono_sample(const int16_t* interleaved, uint32_t frame, uint8_t channels)
{
  if (channels == 1) { return interleaved[frame]; }
  int32_t mixed = (int32_t)interleaved[frame * 2] + interleaved[frame * 2 + 1];
  return (int16_t)(mixed / 2);
}

} // namespace

struct mp3_reader_t {
  uint8_t* input = nullptr;
  int16_t* scratch = nullptr;
  HMP3Decoder decoder = nullptr;
  mp3_scan_t stats;
  bool eof = false;
  size_t valid = 0;
  size_t position = 0;
  size_t input_capacity = stream_input_bytes;
  // Exact rational position of the next output sample, carried across
  // Helix frames. Source rates are <= output_rate, so one carry suffices.
  uint32_t source_index = 0, next_source = 0, fraction = 0;
  uint32_t output_index = 0;
  int16_t previous = 0;
  bool have_previous = false;

  bool init(bool preview) {
    if (preview) input_capacity = 64 * 1024;
    input = (uint8_t*)heap_caps_malloc(input_capacity, MALLOC_CAP_SPIRAM);
    if (!input && preview) {
      input_capacity = stream_input_bytes;
      input = (uint8_t*)heap_caps_malloc(input_capacity, MALLOC_CAP_SPIRAM);
    }
    scratch = (int16_t*)heap_caps_malloc(decoder_samples * sizeof(int16_t),
                                         preview ? MALLOC_CAP_SPIRAM : MALLOC_CAP_INTERNAL);
    decoder = MP3InitDecoder();
    return input && scratch && decoder;
  }
  ~mp3_reader_t() {
    if (decoder) MP3FreeDecoder(decoder);
    free(input);
    free(scratch);
  }
  bool pump(kanplay_ns::storage_read_stream_t* stream, mp3_scan_t* scan,
            int16_t* output, uint32_t target_frames, uint32_t trim_head,
            void (*progress)(), unsigned passes, bool verify_tail = false,
            uint32_t base = 0, uint32_t mask = UINT32_MAX) {
    bool read_error = false;
    for (unsigned pass = 0; pass < passes; ++pass) {
      if (valid - position < 4096 && stream->position < stream->size) {
        memmove(input, input + position, valid - position);
        valid -= position;
        position = 0;
        const int got = kanplay_ns::storage_sd.readStream(stream, input + valid,
                                                          input_capacity - valid);
        if (got <= 0) { read_error = true; break; }
        valid += (size_t)got;
      }
      if (valid - position < 4 || (output && !verify_tail && output_index >= target_frames)) { eof = true; break; }
      const int sync = MP3FindSyncWord(input + position, (int)(valid - position));
      if (sync < 0) {
        position = valid - std::min<size_t>(valid - position, 3);
        if (stream->position >= stream->size) { eof = true; break; }
        continue;
      }
      position += (size_t)sync;
      unsigned char* cursor = input + position;
      int remaining = (int)(valid - position);
      const int result = MP3Decode(decoder, &cursor, &remaining, scratch, 0);
      if (result == ERR_MP3_INDATA_UNDERFLOW && stream->position < stream->size
       && valid - position < input_capacity) {
        memmove(input, input + position, valid - position);
        valid -= position;
        position = 0;
        const int got = kanplay_ns::storage_sd.readStream(stream, input + valid,
                                                          input_capacity - valid);
        if (got <= 0) { read_error = true; break; }
        valid += (size_t)got;
        continue;
      }
      if (result == ERR_MP3_NONE) {
        MP3FrameInfo info = {};
        MP3GetLastFrameInfo(decoder, &info);
        if (info.bitsPerSample != 16 || info.nChans < 1 || info.nChans > 2
         || info.samprate < 8000 || info.samprate > 48000 || info.outputSamps <= 0
         || info.outputSamps > (int)decoder_samples || info.outputSamps % info.nChans != 0) {
          read_error = true;
          break;
        }
        if (scan->source_rate == 0) { scan->source_rate = (uint32_t)info.samprate; }
        if (scan->source_rate != (uint32_t)info.samprate) { read_error = true; break; }
        const uint32_t count = (uint32_t)(info.outputSamps / info.nChans);
        scan->source_frames += count;
        ++scan->decoded_frames;
        if (output) {
          for (uint32_t i = 0; i < count && output_index < target_frames; ++i, ++source_index) {
            const int16_t current = mono_sample(scratch, i, (uint8_t)info.nChans);
            if (!have_previous) { previous = current; have_previous = true; }
            while (output_index < target_frames &&
                   trim_head + next_source + (fraction != 0) <= source_index) {
              // The weighted sum fits int32_t (32768 * 48000 < INT32_MAX).
              const int32_t f = int32_t(fraction);
              output[(base + output_index++) & mask] = !f ? current
                : int16_t((previous * (int32_t(output_rate) - f) + current * f) / int32_t(output_rate));
              fraction += scan->source_rate;
              if (fraction >= output_rate) {
                fraction -= output_rate;
                ++next_source;
              }
            }
            previous = current;
          }
        }
        if ((scan->decoded_frames & 15u) == 0 && progress) { progress(); }
        if (passes == UINT32_MAX && (scan->decoded_frames & 63u) == 0) { M5.delay(1); }
      }
      const size_t next = (size_t)(cursor - input);
      position = next > position ? next : position + 1;
    }
    return !read_error;
  }
};

static bool walk_mp3_stream(kanplay_ns::storage_read_stream_t* stream,
                            mp3_scan_t* scan, int16_t* output,
                            uint32_t target_frames, uint32_t* written,
                            bool* memory_error, uint32_t trim_head,
                            void (*progress)(void), const mp3_preview_info_t* estimate = nullptr)
{
  if (!kanplay_ns::storage_sd.seekStream(stream, estimate ? estimate->offset : 0)) { return false; }
  mp3_reader_t reader;
  if (!reader.init(false)) { *memory_error = true; return false; }
  if (!reader.pump(stream, scan, output, target_frames, trim_head, progress, UINT32_MAX, estimate != nullptr)) return false;
  if (estimate && (scan->source_rate != estimate->source_rate
      || scan->source_frames != estimate->verified_source_frames
      || reader.output_index + 8 < target_frames)) return false;
  if (output && reader.have_previous) {
    while (reader.output_index < target_frames) output[reader.output_index++] = reader.previous;
  }
  if (written) *written = reader.output_index;
  return scan->decoded_frames != 0 && scan->source_frames > 1;
}

bool inspect_mp3_beat(kanplay_ns::storage_read_stream_t* stream, mp3_preview_info_t& info)
{
  info = {};
  auto& sd = kanplay_ns::storage_sd;
  const auto gapless = read_mp3_gapless(stream);
  size_t pos;
  if (!mp3_audio_offset(stream, pos)) return false;
  // Only count frame headers (including VBR). No decoder or PCM on Settings.
  constexpr size_t bytes = 8192;
  auto* buf = (uint8_t*)heap_caps_malloc(bytes, MALLOC_CAP_SPIRAM);
  if (!buf) return false;
  size_t first = 0, end = 0;
  uint32_t samples = 0;
  bool ok = true;
  while (pos + 4 <= stream->size) {
    if (pos + 4 > end) {
      if (!sd.seekStream(stream,pos)) { ok=false; break; }
      int got = sd.readStream(stream,buf,std::min(bytes,stream->size-pos));
      if (got < 4) { ok=false; break; }
      first=pos;
      end=pos+got;
    }
    uint32_t length, rate;
    uint16_t count;
    if (!parse_mp3_frame_header(buf+pos-first,&length,&rate,&count) || pos+length>stream->size) {
      if (samples) break;
      if (pos >= 65536u) { ok=false; break; }
      ++pos;
      continue;
    }
    if (!samples) { info.offset=pos; info.source_rate=rate; }
    if (rate != info.source_rate) { ok=false; break; }
    samples+=count;
    pos+=length;
    if (samples > rate*21u) break;
  }
  // A partial header scan may suffice for Web display but must never
  // truncate an import. Accept only EOF or a trailing ID3v1 tag.
  if (pos == stream->size || (pos + 128 == stream->size && pos + 3 <= end
      && !memcmp(buf + pos - first, "TAG", 3))) info.verified_source_frames = samples;
  free(buf);
  if (!ok || !samples) return false;
  if (gapless.valid) {
    const uint64_t declared = uint64_t(gapless.declared_frames)*gapless.samples_per_frame;
    const uint32_t extra = samples > declared ? samples-declared : 0;
    if (extra <= gapless.samples_per_frame && samples+gapless.samples_per_frame >= declared
        && extra+gapless.delay+gapless.padding < samples) {
      info.trim_head = extra+gapless.delay;
      samples -= info.trim_head + gapless.padding;
    }
  }
  info.frames = (uint64_t(samples)*output_rate+info.source_rate/2)/info.source_rate;
  return true;
}

mp3_reader_t* open_mp3_beat(kanplay_ns::storage_read_stream_t* stream, const mp3_preview_info_t& info)
{
  if (!kanplay_ns::storage_sd.seekStream(stream,info.offset)) return nullptr;
  auto* reader = new(std::nothrow) mp3_reader_t;
  if (reader && !reader->init(true)) { delete reader; return nullptr; }
  return reader;
}

bool pump_mp3_beat(mp3_reader_t* reader, kanplay_ns::storage_read_stream_t* stream,
                   const mp3_preview_info_t& info, int16_t* pcm, uint32_t& filled)
{
  if (!reader->pump(stream,&reader->stats,pcm,info.frames,info.trim_head,nullptr,8)) return false;
  if (reader->stats.source_rate && reader->stats.source_rate != info.source_rate) return false;
  filled = reader->output_index;
  if (reader->eof && filled < info.frames) {
    if (!filled || info.frames-filled > 8) return false;
    while (filled < info.frames) pcm[filled++] = reader->previous;
  }
  return true;
}

bool pump_mp3_beat(mp3_reader_t* reader, kanplay_ns::storage_read_stream_t* stream,
                   const mp3_preview_info_t& info, int16_t* pcm, uint32_t& filled,
                   bool& done, uint32_t base, uint32_t mask, unsigned passes)
{
  if (!reader->pump(stream, &reader->stats, pcm, info.frames, info.trim_head, nullptr,
                    passes, true, base, mask)) return false;
  if (reader->stats.source_rate && reader->stats.source_rate != info.source_rate) return false;
  filled = reader->output_index;
  done = reader->eof;
  if (done) {
    if (reader->stats.source_frames != info.verified_source_frames ||
        !filled || filled + 8 < info.frames) return false;
    while (filled < info.frames) pcm[(base + filled++) & mask] = reader->previous;
  }
  return true;
}

void close_mp3_beat(mp3_reader_t* reader) { delete reader; }
#else
bool inspect_mp3_beat(kanplay_ns::storage_read_stream_t*, mp3_preview_info_t&) { return false; }
mp3_reader_t* open_mp3_beat(kanplay_ns::storage_read_stream_t*, const mp3_preview_info_t&) { return nullptr; }
bool pump_mp3_beat(mp3_reader_t*, kanplay_ns::storage_read_stream_t*, const mp3_preview_info_t&, int16_t*, uint32_t&) { return false; }
bool pump_mp3_beat(mp3_reader_t*, kanplay_ns::storage_read_stream_t*, const mp3_preview_info_t&,
                   int16_t*, uint32_t&, bool&, uint32_t, uint32_t, unsigned) { return false; }
void close_mp3_beat(mp3_reader_t*) {}
#endif

mp3_decode_result_t decode_mp3_mono_48k(const uint8_t* data, size_t size,
                                        uint32_t max_frames, bool truncate,
                                        int16_t** pcm, uint32_t* frames)
{
  if (pcm) { *pcm = nullptr; }
  if (frames) { *frames = 0; }
  if (!data || size < 4 || !pcm || !frames || max_frames < 16) {
    return mp3_decode_result_t::invalid_data;
  }
#if !defined(ARDUINO)
  return mp3_decode_result_t::unsupported_format;
#else
  mp3_scan_t scan;
  if (!scan_mp3(data, size, &scan)) { return mp3_decode_result_t::invalid_data; }

  uint64_t converted_frames = (scan.source_frames * output_rate + scan.source_rate / 2) / scan.source_rate;
  if (converted_frames > max_frames && !truncate) { return mp3_decode_result_t::too_long; }
  uint32_t target_frames = (uint32_t)std::min<uint64_t>(converted_frames, max_frames);
  if (target_frames < 16) { return mp3_decode_result_t::invalid_data; }

  int16_t* output = (int16_t*)heap_caps_malloc((size_t)target_frames * sizeof(int16_t), MALLOC_CAP_SPIRAM);
  int16_t* scratch = (int16_t*)heap_caps_malloc(decoder_samples * sizeof(int16_t), MALLOC_CAP_INTERNAL);
  HMP3Decoder decoder = MP3InitDecoder();
  if (!output || !scratch || !decoder) {
    free(output);
    free(scratch);
    if (decoder) { MP3FreeDecoder(decoder); }
    return mp3_decode_result_t::no_memory;
  }

  unsigned char* cursor = const_cast<unsigned char*>(data);
  int remaining = (int)std::min<size_t>(size, INT32_MAX);
  uint64_t source_index = 0;
  uint32_t output_index = 0;
  int16_t previous = 0;
  bool have_previous = false;

  while (remaining > 4 && output_index < target_frames) {
    int offset = MP3FindSyncWord(cursor, remaining);
    if (offset < 0) { break; }
    cursor += offset;
    remaining -= offset;
    int before = remaining;
    int result = MP3Decode(decoder, &cursor, &remaining, scratch, 0);
    if (result == ERR_MP3_NONE) {
      MP3FrameInfo info = {};
      MP3GetLastFrameInfo(decoder, &info);
      uint32_t frame_count = (uint32_t)(info.outputSamps / info.nChans);
      for (uint32_t i = 0; i < frame_count && output_index < target_frames; ++i, ++source_index) {
        int16_t current = mono_sample(scratch, i, (uint8_t)info.nChans);
        if (!have_previous) {
          previous = current;
          have_previous = true;
        }
        while (output_index < target_frames) {
          uint64_t position = (uint64_t)output_index * scan.source_rate;
          uint64_t base = position / output_rate;
          uint32_t fraction = (uint32_t)(position % output_rate);
          uint64_t required = base + (fraction ? 1 : 0);
          if (required > source_index) { break; }
          if (base == source_index || source_index == 0) {
            output[output_index] = current;
          } else {
            int32_t interpolated = (int32_t)(((int64_t)previous * (output_rate - fraction)
                                             + (int64_t)current * fraction) / output_rate);
            output[output_index] = (int16_t)interpolated;
          }
          ++output_index;
        }
        previous = current;
      }
    }
    if (remaining >= before) {
      ++cursor;
      --remaining;
    }
  }

  while (output_index < target_frames && have_previous) { output[output_index++] = previous; }
  MP3FreeDecoder(decoder);
  free(scratch);
  if (output_index < 16) {
    free(output);
    return mp3_decode_result_t::invalid_data;
  }
  *pcm = output;
  *frames = output_index;
  return mp3_decode_result_t::ok;
#endif
}

mp3_decode_result_t decode_mp3_stream_mono_48k(
  kanplay_ns::storage_read_stream_t* stream, uint32_t max_frames,
  size_t max_pcm_bytes, int16_t** pcm, uint32_t* frames,
  void (*progress)(void))
{
  if (pcm) { *pcm = nullptr; }
  if (frames) { *frames = 0; }
  if (!stream || !stream->isOpen() || !pcm || !frames || max_frames < 16) {
    return mp3_decode_result_t::invalid_data;
  }
#if !defined(ARDUINO)
  return mp3_decode_result_t::unsupported_format;
#else
  bool memory_error = false;
  mp3_preview_info_t estimate;
  if (inspect_mp3_beat(stream, estimate) && estimate.verified_source_frames
      && estimate.frames >= 16 && estimate.frames <= max_frames
      && estimate.frames <= max_pcm_bytes / sizeof(int16_t)) {
    auto* output = (int16_t*)heap_caps_malloc(size_t(estimate.frames) * sizeof(int16_t), MALLOC_CAP_SPIRAM);
    if (output) {
      mp3_scan_t actual;
      uint32_t written = 0;
      if (walk_mp3_stream(stream, &actual, output, estimate.frames, &written, &memory_error,
                          estimate.trim_head, progress, &estimate) && written == estimate.frames) {
        *pcm = output;
        *frames = written;
        return mp3_decode_result_t::ok;
      }
      free(output);
      memory_error = false;
    }
  }
  const mp3_gapless_t gapless = read_mp3_gapless(stream);
  mp3_scan_t scan;
  if (!walk_mp3_stream(stream, &scan, nullptr, 0, nullptr, &memory_error,
                       0, progress)) {
    return memory_error ? mp3_decode_result_t::no_memory
                        : mp3_decode_result_t::invalid_data;
  }
  uint32_t trim_head = 0;
  uint32_t trim_tail = 0;
  if (gapless.valid) {
    const uint64_t declared = (uint64_t)gapless.declared_frames * gapless.samples_per_frame;
    const uint64_t extra = scan.source_frames > declared ? scan.source_frames - declared : 0;
    if (extra <= gapless.samples_per_frame
     && scan.source_frames + gapless.samples_per_frame >= declared
     && extra + gapless.delay + gapless.padding < scan.source_frames) {
      // Some decoders emit the Xing metadata frame as silent PCM; others do
      // not. Trim it only when the scan reports one extra decoded frame.
      trim_head = (uint32_t)extra + gapless.delay;
      trim_tail = gapless.padding;
    }
  }
  const uint64_t audible_frames = scan.source_frames - trim_head - trim_tail;
  const uint64_t converted = (audible_frames * output_rate + scan.source_rate / 2)
                           / scan.source_rate;
  if (converted > max_frames) { return mp3_decode_result_t::too_long; }
  const size_t bytes = (size_t)converted * sizeof(int16_t);
  if (converted < 16) { return mp3_decode_result_t::invalid_data; }
  if (bytes > max_pcm_bytes) { return mp3_decode_result_t::over_budget; }
  int16_t* output = (int16_t*)heap_caps_malloc(bytes, MALLOC_CAP_SPIRAM);
  if (!output) { return mp3_decode_result_t::no_memory; }
  mp3_scan_t second_pass;
  uint32_t written = 0;
  if (!walk_mp3_stream(stream, &second_pass, output, (uint32_t)converted,
                       &written, &memory_error, trim_head, progress)
   || written != converted || second_pass.source_rate != scan.source_rate) {
    free(output);
    return memory_error ? mp3_decode_result_t::no_memory
                        : mp3_decode_result_t::invalid_data;
  }
  *pcm = output;
  *frames = written;
  return mp3_decode_result_t::ok;
#endif
}

} // namespace sampler_ns

#endif
