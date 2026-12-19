// Exercise the firmware parser on a generated SMF without a device or SD card.
import { readFileSync, mkdtempSync, rmSync } from 'node:fs';
import { spawnSync } from 'node:child_process';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import assert from 'node:assert/strict';
import { test } from 'node:test';

import {inspectMidiBeat,writeMidiBeat} from '../docs/sampler-ui/converter/midi-tracks.js';

// One diagnostic hit in bar 2 followed by a long rest.
const original = Uint8Array.from([77,84,104,100,0,0,0,6,0,0,0,1,0,96,
  77,84,114,107,0,0,0,16,0,255,127,2,125,42,131,0,145,38,100,160,0,255,47,0]);
const opts = {startNote:36,startBar:2,bars:1,drumTrack:0,drumChannel:1,bassChannel:-2};
const tagged = writeMidiBeat(inspectMidiBeat(original.buffer),opts);
test('MIDI settings replace only the private header, preserving other events',()=>{
  const parsed = inspectMidiBeat(tagged.buffer);
  assert.deepEqual(parsed.choices,inspectMidiBeat(original.buffer).choices);
  assert.deepEqual(tagged.slice(48),original.slice(22));
  assert.deepEqual(writeMidiBeat(parsed,opts),tagged);
  const changed=writeMidiBeat(parsed,{...opts,bars:2});
  assert.equal(changed.length,tagged.length);
  assert.equal(inspectMidiBeat(changed.buffer).settings.bars,2);
  assert.throws(()=>writeMidiBeat(parsed,{...opts,startBar:3}),/No notes/);
  assert.throws(()=>writeMidiBeat(parsed,{...opts,drumTrack:1}),/Invalid/);
  const future=tagged.slice();
  future[31]=2;
  assert.throws(()=>inspectMidiBeat(future.buffer),/Unsupported/);
});

const source = readFileSync(new URL('../main/sampler/sampler_app.cpp', import.meta.url), 'utf8')
  .replace('#include "sampler_beat_bank.inc"', readFileSync(new URL('../main/sampler/sampler_beat_bank.inc', import.meta.url), 'utf8'));
function functionBody(signature) {
  const start = source.indexOf(signature);
  assert.ok(start >= 0, signature);
  return source.slice(start, source.indexOf('\n}\n', start) + 2);
}

test('MIDI mapping, Bass, Melody/Chord rhythm import, migration and Clear Rec', () => {
  const start = source.indexOf('struct beat_pattern_event_t {');
  const end = source.indexOf('static void normalize_beat_pattern_events', start);
  const cpp = `
#include <algorithm>
#include <cassert>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#include <string>
constexpr uint8_t beat_velocity_default = 110;
constexpr size_t loop_event_max = 512;
constexpr uint32_t loop_min_length_ms = 250;
${source.match(/static constexpr uint32_t pattern_beat_max_ms = \d+;/)[0]}
constexpr uint8_t beat_midi_note_map[] = {36,40,37,39,41,43,45,42,70,49,51,46};
namespace def::pad { constexpr uint8_t pad_count = 12; }
namespace kp {
std::vector<uint8_t> file;
struct Storage {
  bool beginStorage() { return true; }
  int getFileSize(const char*) { return file.size(); }
  int loadFromFileToMemory(const char*, uint8_t* dst, size_t n) {
    memcpy(dst, file.data(), n);
    return n;
  }
} storage_sd;
}
auto temp_alloc(size_t n) { return (uint8_t*)malloc(n); }
uint8_t sanitize_beat_velocity(uint8_t v) { return v; }
${source.slice(start, end)}
${source.match(/struct midi_beat_selection_t \{[\s\S]*?\n\};/)[0]}
${source.match(/static constexpr uint8_t midi_beat_start_notes.*;/)[0]}
${readFileSync(new URL('../main/sampler/sampler_midi_settings.inl', import.meta.url), 'utf8')}
${functionBody('static void normalize_beat_pattern_events(')}
${functionBody('static uint8_t beat_order_for_midi_note(uint8_t note)\n{')}
${functionBody('static bool parse_midi_beat_data(')}
${functionBody('static bool parse_builtin_midi(const uint8_t* data, size_t size, parsed_beat_pattern_t* pattern)\n{')}
${functionBody('static bool parse_midi_beat_file(const char* path, parsed_beat_pattern_t* pattern,\n                                uint8_t start_note, bool* used_notes, bool* has_channel_10,').replace('settings_t* saved)', 'settings_t* saved = nullptr)')}
enum class performance_page_t : uint8_t { sample, drum, bass, melody, chord };
enum class loop_event_type_t : uint8_t { note_on, note_off };
${source.slice(source.indexOf('struct loop_event_t {'), source.indexOf('static_assert(sizeof(loop_event_t)'))}
enum class beat_format_t { none, pattern, audio };
beat_format_t beat_format = beat_format_t::pattern;
struct {
  uint8_t loop_repeats = 2;
  uint32_t fitted_length_msec = 0;
  bool valid = false;
  bool isValid() const { return valid; }
} audio_beat;
std::vector<loop_event_t> loop_events;
struct loop_events_guard_t {};
${source.match(/struct beat_rec_snapshot_t \{[\s\S]*?\n\};/)[0]}
bool melody_free=true, chord_free=true;
const char* performance_page_names[]={"SAMPLE","DRUM","BASS","MELODY","CHORD"};
bool bass_free = true, loop_length_fixed = true;
${functionBody('static bool& free_play_for(')}
${functionBody('static bool section_has_part_pattern(')}
${functionBody('static bool part_in_free_play(')}
uint16_t loop_layer_seq = 50, beat_tempo_bpm_x2, beat_tempo_reference_bpm_x2;
uint32_t loop_length_msec = 3500, beat_pattern_base_length_msec, beat_tempo_reference_base_length_msec;
${functionBody('static bool beat_rec_has_user_events(')}
${functionBody('static void capture_beat_rec(')}
char beat_name[24];
void clear_audio_beat() { audio_beat.valid = false; }
void loop_reset_recording_state() {
  loop_events.clear(); loop_layer_seq = 1;
  loop_length_fixed = audio_beat.isValid();
  loop_length_msec = loop_length_fixed ? 3500 : 4000;
}
void stop_beat_voices() {}
void reset_part_pattern_inputs() {}
static void auto_configure_loop_grid(uint32_t);
uint32_t loop_events_revision = 0;
void advance_loop_events_revision() { ++loop_events_revision; }
void invalidate_loop_timeline_cache() {}
void store_active_loop_section_pattern_metadata() {}
static uint32_t loop_quantize_step_ms(uint32_t);
namespace sampler_audio_t { unsigned step; void setFxQuantizeStepMs(uint32_t ms) { step = ms; } void stopAll() {} }
uint8_t display_order_to_pad(uint8_t order) { return order; }
constexpr uint32_t loop_default_length_ms = 4000;
void update_loop_layer_sequence() {
  loop_layer_seq = 1;
  for (const auto& event : loop_events) {
    loop_layer_seq = std::max<uint16_t>(loop_layer_seq, event.layer + 1);
  }
}
void save_resume_kit() {}
${functionBody('static void append_synth_pattern_notes(')}
bool load_builtin_beat_sounds() { return true; }
bool loop_record_enabled = false;
namespace beat_pool_t { void clear() {} }
${source.slice(source.indexOf('struct builtin_beat_pattern_t'), source.indexOf('static constexpr uint8_t beat_velocity_default'))}
${source.slice(source.indexOf('struct beat_pattern_hit_t'), start)}
${source.slice(source.indexOf('static constexpr beat_pattern_hit_t builtin_pattern_pop'), source.indexOf('static uint8_t builtin_beat_pattern_index'))}
${functionBody('static uint8_t builtin_beat_pattern_index(')}
${functionBody('static bool load_builtin_beat_pattern(uint8_t preset, size_t retained_events)\n{')}
${functionBody('static bool load_midi_beat_file(const char* path, const char* display_name,\n                                uint8_t start_note, bool* skipped_notes, int bass_channel,')}
${functionBody('static void reset_empty_pattern_metadata()')}
static void clear_rec_data();
bool loop_service_busy = false, loop_playing = false, session_state_save_pending = false;
int current_loop_section = 0, bass_confirm_section = -1, loop_swing_amount = 0;
uint32_t bass_confirm_revision = 0, bass_confirm_until = 0;
std::vector<int> loop_undo_history[5];
struct { uint32_t millis() const { return 100; } } M5;
std::string status;
bool sampler_menu_is_japanese() { return false; }
void show_status_message(const char* msg, int, bool) { status = msg; }
bool loop_event_is_pitch_bend(loop_event_type_t) { return false; }
void request_wave_draw() {}
void request_grid_draw() {}
uint32_t loop_start_msec, loop_prev_pos_ms;
uint32_t audio_beat_length_ms() { return 3500; }
${functionBody('static void loop_reset_recording_state_if_empty(void)\n{')}
uint32_t loop_pos_ms(uint32_t) { return 0; }
void play_audio_beat_at(uint32_t) {}
void refresh_sample_grid_loop_intervals() {}
bool loop_quantize_enabled = true;
uint8_t loop_quantize_option_index = 2, loop_note_off_quantize_option_index = 3;
${source.match(/static constexpr const uint32_t loop_quantize_step_options\[\] = .*;/)[0]}
${source.slice(source.indexOf('static uint8_t loop_quantize_option_count(void)\n{'), source.indexOf('static uint8_t sample_loop_grid_index(uint8_t half_steps)\n{'))}
static void set_beat_repeat(uint8_t, bool = false);
${functionBody('static void set_beat_repeat(uint8_t repeats, bool keep_grid)\n{')}
void release_other_mono_notes(performance_page_t, uint8_t) {}
int pad_display_number(uint8_t pad) { return pad + 1; }
int performance_notes(performance_page_t, uint8_t pad, uint8_t* note, int, int) {
  *note = 36 + pad;
  return 1;
}
uint32_t bass_grid_steps() { return 16; }
uint32_t loop_repeat_grid_pos_ms(uint32_t i, uint32_t ms, uint32_t steps, bool, int) {
  return ms * i / steps;
}
${functionBody('static bool has_pattern_play(')}
${source.slice(source.indexOf('static constexpr uint8_t bass_root_flag'), source.indexOf('struct pattern_play_state_t'))}
void request_fn_draw(int) {}
enum class menu_action_t { none, part_set_pattern, part_delete_pattern };
struct { int short_voice = -1, phrase_voice = -1; uint16_t phrase_layer = 0; } part_pattern[8];
uint8_t bass_imported_root_note = 0xff;
uint16_t synth_sounding_layer[5][12] = {}, bass_phrase_layer = 0;
void release_synth_trigger(performance_page_t, uint8_t, int) {}
uint8_t loop_section_count = 1;
struct { bool audio_beat_removed = false; } loop_sections[4];
void vTaskDelay(int) { assert(false); }
int pending_loop_section = -1, pending_loop_section_delete = -1, loop_section_delete_confirm = -1;
constexpr performance_page_t pattern_parts[] = {performance_page_t::bass,performance_page_t::melody,performance_page_t::chord};
void stop_all_audio() { loop_playing = false; }
void request_all_fn_draw();
${functionBody('static bool is_backing_pattern(')}
${functionBody('static void clear_section_content(')}
${functionBody('static bool confirm_part_pattern(')}
${functionBody('static void delete_part_pattern(performance_page_t part)\n{')}
${functionBody('static void set_part_pattern(performance_page_t part)\n{')}
void check_set_pattern() {
  constexpr auto bass = performance_page_t::bass;
  constexpr auto drum = performance_page_t::drum;
  constexpr auto on = loop_event_type_t::note_on, off = loop_event_type_t::note_off;
  loop_length_msec = 1600;
  loop_events = {{drum, 0, on, 0, 0}, {bass, 2, on, 1550, 11}, {bass, 2, off, 40, 11}};
  bass_free = true;
  set_part_pattern(bass);
  assert(!bass_free && loop_events.size() == 3 && loop_events[0].page == drum);
  assert(loop_events[1].midi_note == 38 && loop_events[1].pos_ms == 1550);
  assert(is_bass_pattern_event(loop_events[2]) && loop_events[2].pos_ms == 40);
  set_part_pattern(bass);
  assert(status == "No new recording");
  loop_events.emplace_back(bass, 5, on, 0, 14, bass_root_flag);
  loop_events.emplace_back(bass, 5, on, 400, 15, bass_fill_flag);
  set_part_pattern(bass);
  assert(loop_events.size() == 5 && status.find("REPLACE") != std::string::npos);
  set_part_pattern(bass);
  assert(status == "Pattern set" && loop_events.size() == 5);
  assert(loop_events[1].midi_note == 41 && loop_events[2].pos_ms == 490);
  assert(loop_events[3].midi_note == 41 && loop_events[4].pos_ms == 40);
  clear_rec_data();
  assert(loop_events.size() == 5);
  loop_events = {{bass, 3, on, 0, 16, bass_root_flag}, {bass, 3, on, 300, 17, bass_fill_flag}};
  beat_format = beat_format_t::pattern;
  set_part_pattern(bass);
  assert(loop_events.size() == 2 && loop_events[0].midi_note == 39);
  assert(loop_events[0].pos_ms == 0 && loop_events[1].pos_ms == 90);
  beat_format = beat_format_t::none;
  clear_rec_data();
  assert(loop_length_fixed && loop_length_msec == 1600 && loop_events.size() == 2);
  bass_free = true;
  loop_events.emplace_back(bass, 6, on, 50, 19);
  loop_events.emplace_back(bass, 6, off, 150, 19);
  set_part_pattern(bass);
  assert(bass_free && loop_events.size() == 4);
  set_part_pattern(bass);
  assert(!bass_free && loop_events.size() == 2);
  assert(loop_events.front().midi_note == 42 && loop_events.back().pos_ms == 150);
  loop_events.emplace_back(drum, 1, on, 0, 0);
  loop_events.emplace_back(bass, 2, on, 125, 20);
  loop_events.emplace_back(bass, 2, off, 220, 20);
  loop_events.emplace_back(bass, 1, on, 100, 21, bass_root_flag);
  loop_events.emplace_back(bass, 1, on, 500, 22, bass_fill_flag);
  delete_part_pattern(bass);
  assert(status.find("DELETE") != std::string::npos && loop_events.size() == 7);
  ++current_loop_section;
  delete_part_pattern(bass);
  assert(status.find("DELETE") != std::string::npos && loop_events.size() == 7);
  loop_playing = true;
  delete_part_pattern(bass);
  assert(status == "Pattern deleted" && session_state_save_pending && bass_free);
  assert(loop_events.size() == 5 && loop_events[0].page == drum);
  assert(loop_events[1].layer == 20 && loop_events[2].layer == 20);
  assert(loop_events[3].chord_flags == bass_root_flag && loop_events[4].chord_flags == bass_fill_flag);
  delete_part_pattern(bass);
  assert(status == "No pattern" && loop_events.size() == 5);
  loop_playing = false;
  // A tap at the end of the loop transposes both attacks until the next recorded root.
  bass_free = false;
  loop_events = {{bass, 0, on, 0, 31, bass_pattern_flag},
                 {bass, 2, on, 200, 32, bass_pattern_flag},
                 {bass, 5, on, 1500, 33, bass_root_flag},
                 {bass, 7, on, 400, 34, bass_root_flag},
                 {bass, 0, on, 400, 35, bass_pattern_flag}};
  loop_events[0].midi_note = 36;
  loop_events[1].midi_note = 38;
  loop_events[4].midi_note = 36;
  set_part_pattern(bass);
  set_part_pattern(bass);
  assert(loop_events.size() == 6);
  assert(loop_events[0].midi_note == 41 && loop_events[2].midi_note == 43);
  assert(loop_events[4].midi_note == 43);
  loop_events.assign(loop_event_max - 1, {drum, 0, on, 0, 0});
  loop_events.emplace_back(bass, 1, on, 150, 18);
  bass_free = true;
  set_part_pattern(bass);
  assert(status == "Section is full" && bass_free && !is_bass_pattern_event(loop_events.back()));
}
void track(std::initializer_list<uint8_t> data) {
  kp::file.insert(kp::file.end(), {'M','T','r','k',0,0,0,(uint8_t)data.size()});
  kp::file.insert(kp::file.end(), data);
}
uint32_t loop_capture_zero_until_msec = 0;
${functionBody('static uint32_t loop_display_length_ms(uint32_t now)')}
${functionBody('static uint32_t loop_record_pos_ms(uint32_t now)')}
void request_all_fn_draw() {}
void clear_synth_runtime() {}
void clear_sample_grid_loops() {}
void normalize_synth_note_off_positions_unlocked(uint32_t) {}
uint16_t infer_pattern_bpm_x2(uint32_t) { return 240; }
${functionBody('static uint32_t loop_quantize_grid_pos_ms(uint32_t index, uint32_t length_ms,\n                                          uint32_t steps, uint8_t swing_amount)\n{')}
${functionBody('static uint32_t loop_quantize_grid_pos_ms(uint32_t index, uint32_t length_ms,\n                                          uint32_t steps)\n{')}
${functionBody('static uint32_t weighted_quantize_loop_pos_ms(uint32_t pos_ms, uint32_t length_ms, uint32_t steps)\n{')}
${functionBody('static uint32_t quantize_loop_pos_ms(uint32_t pos_ms, uint32_t length_ms)\n{')}
${functionBody('static uint32_t quantize_loop_note_off_pos_ms(uint32_t pos_ms, uint32_t length_ms)\n{')}
${functionBody('static void quantize_loop_events_to_length(uint32_t length_ms)\n{')}
${functionBody('static void loop_finish_length_capture(uint32_t now)\n{')}
${functionBody('static void service_pattern_capture_limit(uint32_t now)')}
${functionBody('static void clear_rec_data(void)\n{')}
int main() {
  kp::file = {'M','T','h','d',0,0,0,6,0,1,0,3,0,96};
  track({0,0x99,38,110,96,0x99,41,90,96,0x99,61,99,96,0xff,0x2f,0});
  track({0,0xff,3,4,'B','a','s','s',12,0x92,47,80,48,0x82,47,127,0,0xff,0x2f,0});
  track({0,0xc4,38,96,0x94,31,85,48,0x94,31,0,0,0xff,0x2f,0});
  parsed_beat_pattern_t pattern;
  assert(!parse_builtin_midi(kp::file.data(), kp::file.size(), &pattern));
  auto embedded = kp::file;
  for (auto& byte : embedded) {
    if (byte == 0x92) byte = 0x90;
    if (byte == 0x82) byte = 0x80;
  }
  assert(parse_builtin_midi(embedded.data(), embedded.size(), &pattern));
  assert(pattern.events.size() == 3 && pattern.bass_notes.size() == 1);
  assert(parse_midi_beat_file("test", &pattern, 36, nullptr, nullptr, -1, {}));
  assert(pattern.events.size() == 2 && pattern.events[0].order == 2 &&
         pattern.events[1].order == 5 && pattern.skipped_notes);
  assert(pattern.bass_notes.size() == 2);
  assert(pattern.bass_notes[0].note == 47 && pattern.bass_notes[0].velocity == 80);
  assert(pattern.bass_notes[1].note == 31 && pattern.bass_notes[1].velocity == 85);
  for (const auto& note : pattern.bass_notes) assert(note.end_ms - note.start_ms == 250);
  assert(parse_midi_beat_file("test", &pattern, 0, nullptr, nullptr, 2, {}));
  assert(pattern.events[0].order == 1 && pattern.bass_notes.size() == 1);
  assert(parse_midi_beat_file("test", &pattern, 0, nullptr, nullptr, -2, {}));
  assert(pattern.bass_notes.empty());

  assert(!load_midi_beat_file("test", "Capacity check", 36, nullptr, -1, 510, {}));
  assert(loop_length_msec == 3500 && bass_free);
  assert(load_midi_beat_file("test", "With Bass", 36, nullptr, -1, 3, {}));
  assert(!bass_free && loop_events.size() == 12);
  assert(std::count_if(loop_events.begin(), loop_events.end(), is_bass_pattern_event) == 8);
  for (const auto& note : loop_events) {
    if (!is_bass_pattern_event(note) || note.type != loop_event_type_t::note_on) continue;
    assert(note.layer >= 50);
    const auto off = std::find_if(loop_events.begin(), loop_events.end(), [&](const auto& e) {
      return is_bass_pattern_event(e) && e.type == loop_event_type_t::note_off && e.layer == note.layer;
    });
    assert(off != loop_events.end());
    assert((off->pos_ms + loop_length_msec - note.pos_ms) % loop_length_msec == 250);
  }
  auto legacy = loop_events;
  for (auto& event : legacy) event.chord_flags &= ~bass_pattern_flag;
  migrate_imported_bass_events(legacy);
  assert(std::count_if(legacy.begin(), legacy.end(), is_bass_pattern_event) == 8);

  loop_events.emplace_back(performance_page_t::bass, 0, loop_event_type_t::note_on, 100, loop_layer_seq++);
  clear_rec_data();
  assert(loop_events.size() == 12);
  assert(std::count_if(loop_events.begin(), loop_events.end(), is_bass_pattern_event) == 8);
  check_set_pattern();
  constexpr auto melody = performance_page_t::melody, chord = performance_page_t::chord;
  constexpr auto note_on = loop_event_type_t::note_on, note_off = loop_event_type_t::note_off;
  loop_events = {{melody, 4, note_on, 0, 1}, {melody, 4, note_off, 80, 1},
                 {chord, 2, note_on, 100, 2, 7}, {chord, 2, note_off, 260, 2}};
  set_part_pattern(melody);
  assert(!melody_free && chord_free && loop_events.size() == 4);
  set_part_pattern(chord);
  assert(!chord_free && loop_events.size() == 4);
  clear_rec_data();
  assert(loop_events.size() == 4);
  assert(loop_events[0].page == melody && loop_events[0].pad == 4 && loop_events[1].pos_ms == 80);
  assert(loop_events[2].chord_flags == (bass_pattern_flag | 7) && loop_events[3].pos_ms == 260);
  loop_events.emplace_back(chord, 5, note_on, 0, 8, bass_root_flag | 3);
  set_part_pattern(chord);
  assert(loop_events.size() == 5);
  set_part_pattern(chord);
  assert(loop_events.size() == 4 && loop_events[2].pad == 5 && loop_events[2].chord_flags == (bass_pattern_flag | 3));
  delete_part_pattern(melody);
  delete_part_pattern(chord);
  assert(loop_events.size() == 4);
  delete_part_pattern(chord);
  assert(chord_free && !melody_free && loop_events.size() == 2 && loop_events[0].page == melody);

  // One tap during a rest has a visible root and a later audible fill.
  for (auto page : {melody, chord, performance_page_t::bass}) {
    loop_events = {{page, 1, note_on, 0, 7, bass_root_flag | 3},
                   {page, 1, note_on, 100, 7, bass_fill_flag | linked_fill_flag | 3}};
    assert(!is_linked_pattern_fill(loop_events[0]) && is_linked_pattern_fill(loop_events[1]));
    beat_format = beat_format_t::none;
    free_play_for(page) = false;
    assert(part_in_free_play(page));
    set_part_pattern(page);
    assert(!part_in_free_play(page));
    assert(std::any_of(loop_events.begin(), loop_events.end(), [page](const auto& e) {
      return e.page == page && e.pos_ms == 0 && e.type == loop_event_type_t::note_on
          && is_part_pattern_event(e) && !is_linked_pattern_fill(e);
    }));
  }

  for (const auto& entry : beat_catalog) {
    const auto id = builtin_beat_pattern_index(entry.name);
    assert(entry.available() == (id != beat_invalid));
    assert(entry.available() && beat_catalog_lookup(id) == &entry);
    parsed_beat_pattern_t bank;
    assert(parse_builtin_beat_pattern(id, &bank));
    parsed_beat_pattern_t original;
    assert(decode_builtin_beat_pattern(id, &original));
    assert(bank.bass_notes.size() == original.bass_notes.size());
    for (size_t i = 0; i < bank.bass_notes.size(); ++i) {
      const auto& n = bank.bass_notes[i];
      const auto& src = original.bass_notes[i];
      assert(n.note == 36);
      assert(n.start_ms == src.start_ms && n.end_ms == src.end_ms && n.velocity == src.velocity);
    }
    assert(!bank.events.empty() && !bank.bass_notes.empty() && bank.event_count()*4 <= loop_event_max);
    unsigned offbeat = 0;
    for (const auto& gate : bank.melody_notes) {
      const auto phase = (gate.start_ms * 8) % bank.length_ms;
      if (phase > 8 && phase + 8 < bank.length_ms) ++offbeat;
    }
    assert(offbeat > bank.melody_notes.size()/2);
    for (auto* part : {&bank.melody_notes, &bank.chord_notes}) {
      assert(!part->empty());
      uint32_t end = 0;
      for (const auto& gate : *part) {
        assert(gate.start_ms >= end && gate.end_ms > gate.start_ms && gate.end_ms <= bank.length_ms);
        assert(gate.note == 255 && gate.velocity >= 1 && gate.velocity <= 127);
        end = gate.end_ms;
      }
    }
    assert(!bank.skipped_notes && !bank.drum_overflow && !bank.bass_overflow);
    assert(std::abs(int(bank.length_ms * bank.bpm_x2) - 960000) <= 480);
    for (const auto& n : bank.bass_notes) assert(n.start_ms < n.end_ms && n.end_ms <= bank.length_ms);
    for (uint8_t count : {1,2,4}) {
      audio_beat.loop_repeats = count;
      beat_format = beat_format_t::pattern;
      melody_free = chord_free = true;
      assert(load_builtin_beat_pattern(id,0) && !bass_free && !melody_free && !chord_free);
      assert(!beat_rec_has_user_events(false,true));
      beat_rec_snapshot_t saved;
      capture_beat_rec(saved, false, {}, true);
      assert(saved.events.empty());
      for (const auto& event : loop_events) {
        if (event.page == performance_page_t::melody || event.page == performance_page_t::chord)
          assert(event.chord_flags == arp_rhythm_flags && event.midi_note == 255 && event.pad == 0);
      }
      assert(loop_events.size() == count*bank.event_count());
      for (const auto& event : loop_events) {
        if (is_bass_pattern_event(event)
            && event.type == loop_event_type_t::note_on) assert(event.midi_note == 36);
      }
    }
    loop_events.emplace_back(performance_page_t::melody, 2, loop_event_type_t::note_on, 10, 4000);
    assert(beat_rec_has_user_events(false,true));
    beat_rec_snapshot_t recorded;
    capture_beat_rec(recorded, false, {}, true);
    assert(recorded.events.size() == 1 && recorded.events.front().layer == 4000);
    for (uint8_t count : {1,2,4,1}) {
      set_beat_repeat(count);
      assert(loop_events.size() == bank.event_count()*count+1);
      for (const auto& e : loop_events) {
        if (!is_part_pattern_event(e) || e.type != loop_event_type_t::note_on) continue;
        assert(std::count_if(loop_events.begin(), loop_events.end(), [&](const auto& off) {
          return off.layer == e.layer && off.type == loop_event_type_t::note_off && off.page == e.page;
        }) == 1);
      }
    }
  }
  for (uint8_t preset = 0; preset < beat_preset_count; ++preset) {
    assert(builtin_beat_pattern_index(builtin_beat_patterns[preset].token) == preset);
    parsed_beat_pattern_t phrase;
    assert(parse_builtin_beat_pattern(preset, &phrase) && !phrase.bass_notes.empty());
    for (uint8_t repeats : {1, 2, 4}) {
      beat_format = beat_format_t::pattern;
      audio_beat.loop_repeats = repeats;
      bass_free = true;
      assert(load_builtin_beat_pattern(preset, 0) && !bass_free);
      assert(loop_events.size() == repeats * phrase.event_count());
      assert(loop_events.size() <= loop_event_max);
      assert(std::count_if(loop_events.begin(), loop_events.end(), is_bass_pattern_event)
             == repeats * phrase.bass_notes.size() * 2);
    }
    if (preset == beat_preset_four_on_floor) {
      assert(phrase.events.size() == 8 && phrase.bass_notes.size() == 8);
      const int ticks[] = {0, 8, 40, 52};
      const int gates[] = {7, 3, 3, 11};
      for (int i = 0; i < 8; ++i) {
        const auto& note = phrase.bass_notes[i];
        const auto bar = phrase.length_ms / 2;
        assert(phrase.events[i].order == 0 && phrase.events[i].pos_ms == i * bar / 4);
        assert(note.start_ms == (i/4)*bar + ticks[i%4]*bar/64);
        assert(note.end_ms == (i/4)*bar + (ticks[i%4]+gates[i%4])*bar/64);
      }
    }
  }

  // Synthetic event fixture: overlapping notes, two channels in one track,
  // and the same channel in a second track. No pitches survive rhythm import.
  kp::file = {'M','T','h','d',0,0,0,6,0,1,0,3,0,96};
  track({0,0x99,36,100,0,0xff,0x2f,0});
  track({0,0x91,48,55,0,0x91,51,105,0,0x92,61,23,
         12,0x81,48,0,12,0x91,51,0,12,0x82,61,0,0,0xff,0x2f,0});
  track({12,0x91,56,62,12,0x91,58,87,12,0x81,56,0,12,0x81,58,0,0,0xff,0x2f,0});
  midi_beat_selection_t arp;
  arp.bars = 1;
  arp.melody_track = 2; arp.melody_channel = 1;
  arp.chord_track = 1; arp.chord_channel = 1;
  assert(parse_midi_beat_file("test", &pattern, 0, nullptr, nullptr, -2, arp));
  assert(pattern.events.size() == 1 && pattern.bass_notes.empty());
  assert(pattern.chord_notes.size() == 1 && pattern.chord_notes[0].velocity == 105);
  assert(pattern.chord_notes[0].end_ms == 125 && pattern.chord_notes[0].note == 255);
  assert(pattern.melody_notes.size() == 2 && pattern.melody_notes[0].velocity == 62);
  assert(pattern.melody_notes[0].start_ms == 62 && pattern.melody_notes[0].end_ms == 125);
  assert(pattern.melody_notes[1].end_ms == 250 && pattern.melody_notes[1].velocity == 87);
  melody_free = chord_free = true;
  assert(!load_midi_beat_file("test", "Too full", 0, nullptr, -2, 506, arp));
  assert(melody_free && chord_free);
  assert(load_midi_beat_file("test", "Rhythm", 0, nullptr, -2, 505, arp));
  assert(!melody_free && !chord_free && loop_events.size() == 7);
  for (const auto& e : loop_events) {
    if (e.page == performance_page_t::drum) continue;
    assert(is_part_pattern_event(e) && e.pad == 0 && e.midi_note == 255);
    assert(e.chord_flags == arp_rhythm_flags);
  }
  beat_rec_snapshot_t snap;
  loop_events.emplace_back(performance_page_t::melody, 2, loop_event_type_t::note_on, 5, 25);
  arp.chord_track = arp.chord_channel = -1;
  capture_beat_rec(snap, true, arp);
  assert(snap.events.size() == 3 && snap.events.back().layer == 25);
  assert(snap.events.front().page == performance_page_t::chord);
  arp.melody_channel = 7;
  assert(!load_midi_beat_file("test", "Empty source", 0, nullptr, -2, 0, arp));
  assert(loop_events.size() == 8);
  arp.melody_channel = 2; arp.melody_track = 1;
  assert(parse_midi_beat_file("test", &pattern, 0, nullptr, nullptr, -2, arp));
  assert(pattern.melody_notes.size() == 1 && pattern.melody_notes[0].velocity == 23);
  assert(pattern.chord_notes.empty());

  // 3/4 at 60 BPM. Bar 2 starts at tick 288. A Bass gate straddles
  // the left boundary, and a drum note on the right boundary is excluded.
  kp::file = {'M','T','h','d',0,0,0,6,0,1,0,3,0,96};
  track({0,0xff,0x58,4,3,2,24,8,0,0xff,0x51,3,15,66,64,0,0xff,0x2f,0});
  track({0,0x99,36,100,0x82,0x20,0x91,38,110,0x82,0x20,0x91,40,90,0,0xff,0x2f,0});
  track({0x82,0x10,0x91,47,90,32,0x81,47,0,0,0xff,0x2f,0});
  midi_beat_selection_t selection{1,1,2,2,1};
  assert(parse_midi_beat_file("test", &pattern, 36, nullptr, nullptr, 1, selection));
  assert(pattern.length_ms == 3000 && pattern.events.size() == 1);
  assert(pattern.events[0].order == 2 && pattern.events[0].pos_ms == 0);
  assert(pattern.bass_notes.size() == 1 && pattern.bass_notes[0].start_ms == 0);
  assert(pattern.bass_notes[0].end_ms == 166);
  selection.bars = 4;
  assert(parse_midi_beat_file("test", &pattern, 36, nullptr, nullptr, 1, selection));
  assert(pattern.length_ms == 12000);
  assert(!load_midi_beat_file("test", "Capacity check", 36, nullptr, 1, 510, selection));
  assert(load_midi_beat_file("test", "Bar range", 36, nullptr, 1, 3, selection));
  assert(loop_length_msec == 12000 && audio_beat.loop_repeats == 1);
  assert(std::count_if(loop_events.begin(), loop_events.end(), is_bass_pattern_event) == 2);
  // A four-bar source at 48 BPM is exactly 20 s. Both import paths
  // must retain the length and reject excess without replacing the loop.
  kp::file = {'M','T','h','d',0,0,0,6,0,0,0,1,0,96};
  track({0,0xff,0x51,3,0x13,0x12,0xd0,0,0x99,36,100,0x8c,0,0xff,0x2f,0});
  midi_beat_selection_t window{};
  window.bars = 4;
  assert(parse_midi_beat_file("test", &pattern, 36, nullptr, nullptr, -2, {}));
  assert(!pattern.too_long && pattern.length_ms == 20000);
  assert(load_midi_beat_file("test", "20s", 36, nullptr, -2, 0, window));
  set_beat_repeat(4);
  assert(loop_length_msec == 80000);
  ++kp::file[28]; // 1 extra microsecond per quarter
  assert(!parse_midi_beat_file("test", &pattern, 36, nullptr, nullptr, -2, {}));
  assert(pattern.too_long);
  assert(!load_midi_beat_file("test", "Over", 36, nullptr, -2, 0, window));
  assert(loop_length_msec == 80000);
  window.bars = 2;
  assert(parse_midi_beat_file("test", &pattern, 36, nullptr, nullptr, -2, window));
  assert(!pattern.too_long && pattern.length_ms == 10000);
  loop_start_msec = 100;
  loop_playing = loop_record_enabled = true;
  loop_length_fixed = false;
  audio_beat.loop_repeats = 1;
  loop_quantize_option_index = 2;
  loop_swing_amount = 0;
  loop_events = {{melody,1,note_on,630,1}};
  service_pattern_capture_limit(20099);
  assert(!loop_length_fixed && loop_record_pos_ms(20101) == 19999);
  service_pattern_capture_limit(20104);
  assert(loop_length_fixed && loop_length_msec == 20000);
  assert(loop_quantize_steps() == 32 && loop_events.front().pos_ms == 625);
  loop_length_msec = 80000;
  service_pattern_capture_limit(90000);
  assert(loop_length_msec == 80000);
  loop_length_fixed = false;
  beat_format = beat_format_t::none;
  service_pattern_capture_limit(30100);
  assert(!loop_length_fixed && loop_display_length_ms(30100) == 30000);

  // Empty sections, manual END and preselected Repeat must preserve Note Grid.
  for (unsigned index=0; index<5; ++index) {
    loop_length_fixed = false;
    loop_quantize_option_index = index;
    auto_configure_loop_grid(4000);
    const unsigned steps = 8u << index;
    assert(loop_quantize_steps() == steps);
    loop_events = {{melody,1,note_on,4000/steps+1,1},{melody,1,note_off,6000/steps,1}};
    loop_finish_length_capture(4100);
    assert(loop_quantize_steps() == steps && loop_note_off_quantize_steps() == 2*steps);
    // Note On rounds the pair midpoint; Note Off floors the finer grid.
    assert(loop_events[0].pos_ms == (8000/steps + 1)/2 && loop_events[1].pos_ms == 6000/steps);
    assert(sampler_audio_t::step == 4000/steps);
  }
  beat_format = beat_format_t::pattern;
  loop_length_fixed = false;
  loop_quantize_enabled = false;
  loop_events = {{melody,1,note_on,137,1}};
  audio_beat.loop_repeats = 2;
  loop_finish_length_capture(4100);
  assert(loop_length_msec == 8000 && loop_quantize_steps() == 128);
  assert(loop_events.front().pos_ms == 137 && !loop_quantize_enabled);
  loop_quantize_enabled = true;

  loop_length_fixed = false;
  loop_quantize_option_index = 2;
  loop_swing_amount = 60;
  audio_beat.loop_repeats = 1;
  loop_events = {{melody,1,note_on,143,1}};
  loop_finish_length_capture(4100);
  assert(loop_events.front().pos_ms == 150 && loop_swing_amount == 60);
  loop_swing_amount = 0;

  // Imported drums and synth patterns share the backing layer, while live
  // drum hits, root gestures, linked fills and ordinary notes must survive.
  const auto drums = performance_page_t::drum;
  const auto basspart = performance_page_t::bass;
  beat_format = beat_format_t::pattern;
  loop_length_fixed = true; loop_length_msec = 8000;
  beat_tempo_bpm_x2 = 240; audio_beat.loop_repeats = 4;
  loop_events = {{drums, 1, note_on, 0, 0}, {drums, 2, note_on, 500, 1},
                 {performance_page_t::sample, 2, note_on, 900, 2},
                 {basspart, 2, note_on, 600, 3, bass_root_flag},
                 {basspart, 2, note_on, 700, 3, bass_fill_flag | linked_fill_flag}};
  for (auto part : pattern_parts) {
    free_play_for(part) = false;
    loop_events.emplace_back(part, 1, note_on, 0, 4, bass_pattern_flag);
    loop_events.emplace_back(part, 1, note_off, 100, 4, bass_pattern_flag);
  }
  loop_section_count = 2;
  clear_section_content(false);
  assert(loop_events.size()==4 && loop_events.front().layer==1 && loop_events.back().pos_ms==700);
  for (auto part : pattern_parts) assert(part_in_free_play(part) && !free_play_for(part));
  assert(loop_length_fixed && loop_length_msec==8000 && beat_tempo_bpm_x2==240);
  assert(beat_pattern_base_length_msec==8000 && audio_beat.loop_repeats==1);
  clear_rec_data();
  assert(loop_events.size()==1 && loop_events.front().page==drums && loop_events.front().layer==1);
  assert(loop_length_fixed && loop_length_msec==8000 && beat_pattern_base_length_msec==8000);

  // Hand-played hits in later repeats must keep their positions and layers.
  beat_pattern_base_length_msec=2000; audio_beat.loop_repeats=4;
  loop_quantize_option_index=4;
  loop_events={{drums,0,note_on,0,0},{drums,4,note_on,7500,15,0,99},
               {drums,4,note_off,7750,15},{melody,3,note_on,100,16},
               {chord,2,note_on,50,17},{performance_page_t::sample,3,note_on,250,18}};
  clear_rec_data();
  clear_rec_data();
  assert(loop_events.size()==3 && loop_events[0].layer==0 && loop_layer_seq==16);
  assert(loop_events[1].pos_ms==7500 && loop_events[1].velocity==99);
  assert(loop_events[2].type==note_off && loop_events[2].pos_ms==7750);
  assert(beat_pattern_base_length_msec==2000 && audio_beat.loop_repeats==4);
  assert(loop_length_msec==8000 && loop_quantize_option_index==4);
  clear_section_content(true);
  assert(loop_events.empty() && !loop_length_fixed && !beat_pattern_base_length_msec);

  // A Beat recorded from scratch has no preset layer or base length.
  beat_format=beat_format_t::none; loop_length_fixed=true; loop_length_msec=3100;
  loop_events={{drums,2,note_on,2900,8},{basspart,1,note_on,300,9}};
  clear_rec_data();
  assert(loop_events.size()==1 && loop_events[0].pos_ms==2900 && loop_length_msec==3100 && loop_length_fixed);
  loop_events={{melody,2,note_on,0,1}};
  clear_rec_data();
  assert(loop_events.empty() && !loop_length_fixed);
  beat_format=beat_format_t::pattern;
  loop_section_count = 1;
  loop_events = {{drums, 0, note_on, 0, 0},{chord, 0, note_on, 10, 1, bass_pattern_flag}};
  loop_length_fixed = true;
  clear_section_content(false);
  assert(loop_events.empty() && !loop_length_fixed && bass_free && melody_free && chord_free);
  loop_events = {{melody,0,note_on,0,2,bass_pattern_flag},{melody,0,note_off,80,2,bass_pattern_flag}};
  loop_length_fixed = true;
  delete_part_pattern(melody); delete_part_pattern(melody);
  assert(loop_events.empty() && !loop_length_fixed);
  loop_events = {{drums,0,note_on,0,1}};
  loop_length_fixed = true;
  clear_section_content(true);
  assert(loop_events.empty() && !loop_length_fixed);
  audio_beat.valid = true; beat_format = beat_format_t::audio; loop_section_count = 2;
  current_loop_section=1;
  loop_events = {{melody,2,note_on,0,4}};
  clear_rec_data();
  assert(loop_events.empty() && audio_beat.valid && !loop_sections[1].audio_beat_removed);
  clear_section_content(true);
  assert(loop_sections[1].audio_beat_removed && !loop_sections[0].audio_beat_removed);
  current_loop_section=0;
  assert(loop_events.empty() && audio_beat.valid && loop_length_fixed && loop_length_msec==3500);
  loop_section_count = 1;
  clear_section_content(true);
  assert(!audio_beat.valid && !loop_length_fixed);

  {
    kp::file = {${tagged.join(',')}};
    parsed_beat_pattern_t check;
    midi_file_settings_t saved;
    assert(parse_midi_beat_file("test",&check,0,nullptr,nullptr,-1,{},&saved));
    assert(saved.selection.bars==1 && saved.selection.start_bar==2 && saved.bass_channel==-2);
    assert(check.length_ms==2000 && check.events.size()==1 && check.events[0].order==2 && check.events[0].pos_ms==0);
    assert(load_midi_beat_file("test","test",saved.start_note,nullptr,saved.bass_channel,0,saved.selection));
    kp::file[31]=2;
    assert(!parse_midi_beat_file("test",&check,0,nullptr,nullptr,-1,{},&saved));
    kp::file = {${original.join(',')}};
    assert(!parse_midi_beat_file("test",&check,0,nullptr,nullptr,-1,{},&saved));
    assert(!saved.selection.bars && check.too_long);
  }
}`;
  const dir = mkdtempSync(join(tmpdir(), 'midi-beat-test-'));
  try {
    const binary = join(dir, 'parser');
    const compile = spawnSync(process.env.CXX || 'c++',
      ['-std=c++17', '-x', 'c++', '-o', binary, '-'], {input:cpp, encoding:'utf8'});
    assert.equal(compile.status, 0, compile.error?.message || compile.stderr);
    const result = spawnSync(binary, [], {encoding:'utf8'});
    assert.equal(result.status, 0, result.stderr);
  } finally {
    rmSync(dir,{recursive:true});
  }
});
