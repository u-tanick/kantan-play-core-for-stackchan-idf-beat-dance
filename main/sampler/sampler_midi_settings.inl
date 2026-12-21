// Matches converter/midi-tracks.js. A zero-delta sequencer-specific event
// starts the first MTrk. Untagged files keep the legacy mapping dialog.
struct midi_file_settings_t {
  midi_beat_selection_t selection{};
  int bass_channel = -1;
  uint8_t start_note = 0;
};

static bool read_midi_settings(const uint8_t* data, size_t size, midi_file_settings_t& out)
{
  out = {};
  auto read16 = [](const uint8_t* p) { return p[0] * 256 + p[1]; };
  auto length = [&](const uint8_t* p) { return (uint32_t)read16(p) * 65536u + read16(p+2); };
  if (size < 14 || length(data+4) > size-8) return false;
  for (size_t pos = 8 + length(data+4); pos + 8 <= size;) {
    const uint32_t n = length(data + pos + 4);
    const bool track = memcmp(data+pos, "MTrk", 4) == 0;
    pos += 8;
    if (n > size-pos) return false;
    if (!track) { pos += n; continue; }
    const uint8_t* p = data + pos;
    if (n < 9 || p[0] || p[1] != 0xff || p[2] != 0x7f || p[4] != 0x7d
        || memcmp(p+5, "KTBT", 4)) return true;
    if (n < 26 || p[3] != 22 || p[9] != 1) return false;
    auto& s = out.selection;
    out.start_note = p[10];
    s.bars = p[11];
    s.start_bar = read16(p+12);
    if (!s.start_bar || (s.bars != 1 && s.bars != 2 && s.bars != 4)
        || std::find(std::begin(midi_beat_start_notes), std::end(midi_beat_start_notes),
                     out.start_note) == std::end(midi_beat_start_notes)) return false;
    auto part = [&](int offset, int& index, int& channel, bool bass = false) {
      index = read16(p+offset)-1;
      channel = p[offset+2]-2;
      if (index < 0) return bass ? channel < 16 && channel != 9 : channel == -1;
      return index < read16(data+10) && channel >= 0 && channel < 16
          && (offset == 14 || index != s.drum_track || channel != s.drum_channel);
    };
    return part(14, s.drum_track, s.drum_channel)
        && part(17, s.bass_track, out.bass_channel, true)
        && part(20, s.melody_track, s.melody_channel)
        && part(23, s.chord_track, s.chord_channel);
  }
  return false;
}
