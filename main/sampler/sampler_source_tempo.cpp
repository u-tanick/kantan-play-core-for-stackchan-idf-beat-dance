// SPDX-License-Identifier: MIT
#include "sampler_source_tempo.hpp"

#if defined(KANPLAY_SAMPLER)
#include "../file_manage.hpp"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <string_view>
#include <memory>
#include <new>

namespace sampler_ns {
namespace {
using std::string_view;
using read_at_t = bool (*)(void*, size_t, uint8_t*, size_t);

uint32_t read_number(const uint8_t* data, size_t size, unsigned bits)
{
  uint32_t value = 0;
  for (size_t i = 0; i < size; ++i) value = (value << bits) | data[i];
  return value;
}

uint16_t bpm_x100(double bpm)
{
  return bpm >= 20 && bpm <= 480 ? (uint16_t)std::lround(bpm * 100) : 0;
}

bool number(string_view text, double& value)
{
  if (text.empty() || text.size() >= 40) return false;
  char buffer[40] = {};
  memcpy(buffer, text.data(), text.size());
  char* end = nullptr;
  value = std::strtod(buffer, &end);
  if (end == buffer || !std::isfinite(value)) return false;
  while (*end == ' ' || *end == '\r' || *end == '\n' || *end == '\t') ++end;
  return end == buffer + text.size();
}

uint16_t ixml_bpm(string_view xml)
{
  uint16_t tempo = 0;
  for (const auto tag : {string_view("<BPM>"), string_view("<TEMPO>")}) {
    for (size_t at = xml.find(tag); at != string_view::npos; at = xml.find(tag, at + tag.size())) {
      const size_t start = at + tag.size();
      const auto value = xml.substr(start, xml.find('<', start) - start);
      double parsed;
      if (!number(value, parsed)) continue;
      const uint16_t next = bpm_x100(parsed);
      if (!next || (tempo && tempo != next)) return 0;
      tempo = next;
    }
  }
  if (tempo) return tempo;

  // Cubase Tempo Definition stores pairs of musical ticks and seconds.
  // Accept a single slope only, so a tempo map cannot silently become a BPM.
  const auto steinberg = xml.find("<STEINBERG>");
  if (steinberg == string_view::npos) return 0;
  xml = xml.substr(steinberg, xml.find("</STEINBERG>", steinberg) - steinberg);
  const auto read_marker = [&](size_t& pos, string_view name, double& parsed) {
    const size_t marker = xml.find(name, pos);
    if (marker == string_view::npos) return false;
    const size_t start = xml.find("<VALUE>", marker);
    if (start == string_view::npos || start >= xml.find("</ATTR>", marker)) return false;
    const size_t end = xml.find("</VALUE>", start + 7);
    if (end == string_view::npos) return false;
    pos = end + 8;
    return number(xml.substr(start + 7, end - start - 7), parsed);
  };
  double prev_ppq = 0, prev_seconds = 0, reference = 0;
  bool have_marker = false;
  size_t pos = 0;
  while (xml.find("<NAME>AudioMarkerPpq</NAME>", pos) != string_view::npos) {
    double ppq, seconds;
    if (!read_marker(pos, "<NAME>AudioMarkerPpq</NAME>", ppq)
     || !read_marker(pos, "<NAME>AudioMarkerValue</NAME>", seconds)) return 0;
    if (have_marker) {
      const double elapsed = seconds - prev_seconds;
      const double ticks = ppq - prev_ppq;
      if (ticks <= 0 || elapsed == 0) return 0;
      const double bpm = 60.0 * ticks / (480.0 * std::abs(elapsed));
      if (!bpm_x100(bpm) || (reference && std::abs(reference - bpm) > reference * 0.001)) return 0;
      if (!reference) reference = bpm;
    }
    have_marker = true;
    prev_ppq = ppq;
    prev_seconds = seconds;
  }
  return bpm_x100(reference);
}

uint16_t read_wav_tempo(void* source, size_t size, read_at_t read)
{
  uint16_t acid = 0, ixml = 0, frame_bytes = 0;
  uint32_t beats = 0, rate = 0, data_bytes = 0;
  for (size_t pos = 12; size - pos >= 8;) {
    uint8_t header[8];
    if (!read(source, pos, header, sizeof(header))) break;
    pos += sizeof(header);
    uint32_t bytes;
    memcpy(&bytes, header + 4, sizeof(bytes));
    if (bytes > size - pos) break;
    if (!memcmp(header, "acid", 4) && bytes >= 24) {
      uint8_t body[24];
      if (read(source, pos, body, sizeof(body))) {
        float bpm;
        memcpy(&bpm, body + 20, sizeof(bpm));
        acid = bpm_x100(bpm);
        if (!(body[0] & 1u)) memcpy(&beats, body + 12, sizeof(beats));
      }
    } else if (!memcmp(header, "fmt ", 4) && bytes >= 16) {
      uint8_t fmt[16];
      if (read(source, pos, fmt, sizeof(fmt))) {
        memcpy(&rate, fmt + 4, sizeof(rate));
        memcpy(&frame_bytes, fmt + 12, sizeof(frame_bytes));
      }
    } else if (!memcmp(header, "data", 4)) {
      data_bytes = bytes;
    } else if (!memcmp(header, "iXML", 4) && bytes && bytes <= 128 * 1024) {
      std::unique_ptr<uint8_t[]> xml(new (std::nothrow) uint8_t[bytes]);
      if (xml && read(source, pos, xml.get(), bytes)) {
        ixml = ixml_bpm({reinterpret_cast<const char*>(xml.get()), bytes});
      }
    }
    pos += bytes;
    if ((bytes & 1u) && pos < size) ++pos;
  }
  const uint32_t frames = frame_bytes ? data_bytes / frame_bytes : 0;
  const uint16_t loop_bpm = frames ? bpm_x100(60.0 * beats * rate / frames) : 0;
  return loop_bpm ? loop_bpm : acid ? acid : ixml;
}

uint16_t read_id3_tempo(void* source, size_t size, read_at_t read, const uint8_t* tag)
{
  const uint8_t version = tag[3];
  if (version < 2 || version > 4 || (tag[5] & 0x80)) return 0;
  if ((tag[6] | tag[7] | tag[8] | tag[9]) & 0x80) return 0;
  const size_t end = 10 + read_number(tag + 6, 4, 7);
  if (end > size || end > 1024 * 1024) return 0;
  size_t pos = 10;
  if (tag[5] & 0x40) {
    uint8_t length[4];
    if (version == 2 || end - pos < sizeof(length)
     || !read(source, pos, length, sizeof(length))) return 0;
    const size_t skip = read_number(length, 4, version == 4 ? 7 : 8) + (version == 3 ? 4u : 0u);
    if (skip < 4 || skip > end - pos) return 0;
    pos += skip;
  }
  const size_t header_size = version == 2 ? 6 : 10;
  while (end - pos >= header_size) {
    uint8_t header[10] = {};
    if (!read(source, pos, header, header_size) || !header[0]) break;
    pos += header_size;
    const uint32_t bytes = read_number(header + (version == 2 ? 3 : 4),
                                     version == 2 ? 3 : 4, version == 4 ? 7 : 8);
    if (bytes > end - pos) break;
    if (!memcmp(header, version == 2 ? "TBP" : "TBPM", version == 2 ? 3 : 4)
     && header[9] == 0 && bytes >= 2 && bytes <= 40) {
      uint8_t body[40];
      if (!read(source, pos, body, bytes)) return 0;
      char numeric[40];
      size_t count = 0;
      size_t offset = 1;
      bool little_endian = false;
      if (body[0] == 1) {
        if (bytes < 5) return 0;
        little_endian = body[1] == 0xff && body[2] == 0xfe;
        if (!little_endian && !(body[1] == 0xfe && body[2] == 0xff)) return 0;
        offset = 3;
      }
      if (body[0] == 1 || body[0] == 2) {
        for (; offset + 1 < bytes; offset += 2) {
          if (body[offset + (little_endian ? 1 : 0)]) return 0;
          const uint8_t ch = body[offset + (little_endian ? 0 : 1)];
          if (!ch) break;
          numeric[count++] = (char)ch;
        }
      } else if (body[0] == 0 || body[0] == 3) {
        for (; offset < bytes && body[offset]; ++offset) numeric[count++] = (char)body[offset];
      }
      double bpm;
      return number({numeric, count}, bpm) ? bpm_x100(bpm) : 0;
    }
    pos += bytes;
  }
  return 0;
}

uint16_t read_tempo(void* source, size_t size, read_at_t read)
{
  uint8_t header[12];
  if (size < sizeof(header) || !read(source, 0, header, sizeof(header))) return 0;
  if (!memcmp(header, "RIFF", 4) && !memcmp(header + 8, "WAVE", 4)) {
    return read_wav_tempo(source, size, read);
  }
  return memcmp(header, "ID3", 3) ? 0 : read_id3_tempo(source, size, read, header);
}
}

uint16_t read_source_tempo(const uint8_t* data, size_t size)
{
  if (!data) return 0;
  return read_tempo((void*)data, size, [](void* source, size_t pos, uint8_t* out, size_t bytes) {
    memcpy(out, static_cast<const uint8_t*>(source) + pos, bytes);
    return true;
  });
}

uint16_t read_source_tempo(kanplay_ns::storage_read_stream_t* stream)
{
  if (!stream) return 0;
  auto& sd = kanplay_ns::storage_sd;
  const uint16_t tempo = read_tempo(stream, stream->size, [](void* source, size_t pos, uint8_t* out, size_t bytes) {
    auto* file = static_cast<kanplay_ns::storage_read_stream_t*>(source);
    auto& storage = kanplay_ns::storage_sd;
    if (!storage.seekStream(file, pos)) return false;
    return storage.readStream(file, out, bytes) == (int)bytes;
  });
  sd.seekStream(stream, 0);
  return tempo;
}
}
#endif
