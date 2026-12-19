"""Exercise the offline renderer and pad selection with simulated SD and transport."""
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
app = (root / "main/sampler/sampler_app.cpp").read_text()
views = app[app.index("static uint32_t stretch_target_frames("):app.index("struct chop_edge_t {")]
transport = app[app.index("static void preview_edit_transport(bool press)"):app.index("static void service_edit_beat_preview(")]
pad_order = app[app.index("static uint8_t display_order_to_pad(uint8_t order) {"):app.index("static uint8_t pad_display_number(uint8_t pad) {")]
chop = app[app.index("static bool sampler_has_chop_groups("):app.index("static void restore_beat_rec(")]
chop += app[app.index("static void update_chop_speeds("):app.index("static bool fit_loaded_beat_to_length(")]
service = app[app.index("static int retire_stale_stretches("):app.index("static void service_pending_session_save(void)\n{")]
grid = app[app.index("static constexpr const int32_t grid_y "):app.index("static constexpr const int32_t grid_cache_w ")]
source_policy = app[app.index("static bool source_is_backed("):app.index("static void draw_source_save(")]
save_state = app[app.index("enum class source_save_t"):app.index("static void answer_source_save(bool save);")]
save_response = app[app.index("static void answer_source_save(bool save)\n{"):app.index("static void write_u16_le(uint8_t* out, uint16_t value)\n{")]
pool = (root / "main/sampler/sampler_pool.cpp").read_text()
clone = pool[pool.index("bool sampler_pool_t::clone("):pool.index("void sampler_pool_t::erase(")]
source = r'''
#include <cassert>
#include <cmath>
#include <cstdio>
#include <vector>
#define M5UNIFIED_PC_BUILD 1
#include "main/sampler/sampler_pool.hpp"
#include "main/sampler/sampler_stretch.hpp"
namespace sampler_ns {
sample_slot_t sampler_pool_t::slot[def::pad::pad_count];
size_t available = 0;
size_t sampler_pool_t::freeBytes() { return available; }
bool loop_playing, performance_record_active, performance_record_finishing;
bool pending_sample_sync, session_state_save_pending;
bool processing_screen_visible, ui_surface_exclusive, edit_timing_page, sample_grid_loop_active_mask, pad_repeat_active_mask;
int edit_pad = -1, recording_pad = -1, edit_param = 3;
unsigned bpm = 13000;
unsigned transport_bpm_x100() { return bpm; }
bool physical_input_pending() { return false; }
bool sound_priority_active() { return false; }
bool active_voice, tap_tempo_active, tempo_scope_pending;
bool sampler_cpu_has_active_voice() { return active_voice; }
struct sampler_music_player_t { static bool isPlaying() { return false; } };
int screens, closes;
void menu_close() { ++closes; }
void stop_all_audio() { loop_playing = false; }
void wait_ui_dirty_transfers() {}
void draw_wait_screen_frame(bool& drawn, uint8_t&, const char*, const char*, unsigned) {
  if (!drawn) { ++screens; drawn = true; }
}
struct {
  struct {
    int width() { return 320; }
    int height() { return 240; }
    void fillRect(int x, int y, int w, int h, unsigned) {
      assert(x >= 0 && x+w <= width() && y+h <= height() && w > 0);
    }
  } Display;
  void delay(int) {}
  unsigned millis() { return 0; }
  unsigned micros() { static unsigned us = 0; return us += 500; }
} M5;
namespace kp {
struct {
  bool mounted = false;
  bool isMounted() { return mounted; }
  int getFileSize(const char* path) {
    assert(mounted && path[0] == '/');
    return 100;
  }
} storage_sd;
}
void request_wave_draw() {}
void refresh_sample_grid_loop_intervals() {}
void advance_loop_events_revision() {}
void invalidate_loop_timeline_cache() {}
int previews = 0;
enum class performance_page_t { sample, drum };
enum class mixer_part_t { beat };
performance_page_t edit_source_page = performance_page_t::sample;
bool edit_synth_page, sustain_enabled, edit_preview_source_reverse;
bool edit_preview_transport_active, edit_beat_preview_repeat_active;
unsigned edit_preview_source_start, edit_preview_source_end, edit_beat_preview_next_msec;
sample_slot_t& edit_sample_slot() { return sampler_pool_t::slot[edit_pad]; }
bool synth_sustain_parameters(const sample_slot_t&, unsigned, unsigned*, unsigned*, uint16_t*) {
  return sustain_enabled;
}
void stop_sample_grid_loop(int, bool = true) {}
void play_sample_sustain_voice(int, bool) { ++previews; }
void trigger_pad(int) { ++previews; }
bool sample_voice_live[def::pad::pad_count] = {};
uint16_t sample_sounding_layer[def::pad::pad_count] = {};
unsigned preview_offset = 0;
void play_sample_once(int pad, uint32_t offset) { assert(pad == edit_pad); preview_offset = offset; }
int sample_loop_interval_ms(const sample_slot_t&) { return 0; }
int mixer_scaled_volume_q8(mixer_part_t, int) { return 0; }
struct sampler_audio_t {
  static void stop(int) {}
  static void release(int) {}
  static void play(...) { assert(false); }
};
char status[96];
void show_status_message(const char* msg, int, bool) { strcpy(status, msg); }
int pad_display_number(int i) { return i+1; }
void* temp_alloc(size_t bytes) { return malloc(bytes); }
char current_kit_path[96] = {};
bool save_ok, recording_processing_static_drawn;
int recording_processing_frame, failures, tempo_decision, commits;
enum class menu_action_t { beat_half_speed, beat_double_speed };
void menu_execute_action(menu_action_t) {}
void draw_recording_processing_frame(const char*) {}
bool save_source_project() { return save_ok; }
void draw_source_save(bool failed) { assert(failed); ++failures; }
void finish_tap_tempo(bool ok) { tempo_decision = ok ? 1 : -1; }
void draw_menu_header(bool) {}
void draw_menu(bool) {}
void commit_edit() { ++commits; }
void exit_edit(bool) {}
void draw_all() {}
void update_all_leds() {}
sample_asset_t cloned_asset;
sample_asset_t* pool_create_asset(uint32_t count) {
  cloned_asset = {};
  cloned_asset.pcm = (int16_t*)malloc(count * sizeof(int16_t));
  cloned_asset.frames = count;
  return &cloned_asset;
}
void pool_retain_asset(sample_asset_t* asset) { ++asset->references; }
void sampler_pool_t::analyzeBaseNote(uint8_t) {}
void build_waveform_cache(sample_slot_t&) {}
''' + clone + pad_order + views + transport + chop + service + grid + source_policy + save_state + save_response + r'''
}
int main() {
  using namespace sampler_ns;
  // Only the normal OK and Back tiles respond, including their outer pixels.
  for (int y = 0; y < 320; ++y) {
    for (int x = 0; x < 240; ++x) {
      int expected = -1;
      if (x >= fn_x && x < fn_x + fn_w) {
        const int row = (y - grid_y) / row_pitch;
        if (row >= 1 && row <= 2 && (y - grid_y) % row_pitch < cell_h) { expected = row; }
      }
      assert(source_save_button_at(x, y) == expected);
    }
  }
  std::vector<int16_t> pcm(192000);
  for (unsigned i = 0; i < pcm.size(); ++i) {
    pcm[i] = int(16000 * sin(6.283185307 * 440 * i / 48000));
  }
  const auto original = pcm;
  sample_asset_t asset{};
  auto& slot = sampler_pool_t::slot[0];
  slot.pcm = asset.pcm = pcm.data();
  slot.frames = asset.frames = pcm.size();
  asset.references = 1;
  slot.asset = &asset;
  slot.sample_rate = 48000;
  // Speed is independent of BPM metadata, folding, and the voice Pitch.
  available = 1024 * 1024;
  for (unsigned source : {0u, 12000u}) {
    slot.setSourceTempo(source);
    for (bool sync : {false, true}) {
      slot.beat_sync_enabled = sync;
      for (unsigned speed : {50u, 200u}) {
        slot.speed_percent = speed;
        assert(reserve_time_render(slot,bpm));
        assert(finish_pad_render(slot,bpm));
        const auto view = sample_playback_view(slot);
        const double rate = (source && sync ? 130.0 / 120.0 : 1.0) * speed / 100;
        assert(std::abs(view.frames - slot.frames / rate) < 1);
        assert(view.pitch == 256 && std::abs(sample_playback_pitch(slot) - rate * 256) <= .5);
        assert(std::abs(view.offset(12000) - 12000 / rate) < 1);
        assert(stretch_target_frames(slot,6500)==view.frames);
        unsigned cycles = 0;
        for (unsigned i=1; i<view.frames; ++i)
          if(view.pcm[i-1]<=0 && view.pcm[i]>0) ++cycles;
        assert(std::abs(48000.0 * cycles / view.frames - 440) < 2);
      }
    }
  }
  const auto previous = asset.stretched;
  available = 0;
  slot.speed_percent = 50;
  assert(!reserve_time_render(slot,bpm) && asset.stretched == previous);
  slot.speed_percent = 200;
  assert(stretch_ready(slot,bpm) && pcm==original);
  slot.speed_percent = 100;
  slot.setSourceTempo(0);
  retire_stale_stretches(bpm,false);
  assert(!asset.stretched);
  // New recordings and files without tempo tags start unsynced.
  assert(!slot.beat_sync_enabled && !stretch_target_frames(slot, 13000));
  slot.setSourceTempo(0);
  assert(!slot.beat_sync_enabled && !slot.beatSyncAvailable());
  slot.beat_sync_enabled = true;
  assert(slot.bindSyncTempo(12000) && !stretch_target_frames(slot, 12000));
  assert(stretch_target_frames(slot, 13000) < slot.frames);
  slot.beat_sync_enabled = false;
  assert(!stretch_target_frames(slot, 13000));
  slot.beat_sync_enabled = true;
  assert(!slot.bindSyncTempo(13000) && slot.source_bpm_x100 == 12000);
  slot.setSourceTempo(0);
  slot.beat_sync_enabled = true;
  assert(!slot.bindSyncTempo(0) && slot.awaitsSyncTempo());
  pending_sample_sync = loop_playing = true;
  bpm = 0;
  service_sample_stretch(0);
  assert(slot.awaitsSyncTempo() && !session_state_save_pending);
  bpm = 12650;
  service_sample_stretch(1);
  assert(!pending_sample_sync && session_state_save_pending && slot.source_bpm_x100 == bpm);
  assert(!stretch_target_frames(slot, bpm));
  session_state_save_pending = loop_playing = false;
  bpm = 13000;
  slot.setSourceTempo(12000);
  assert(slot.beat_sync_enabled);
  strcpy(slot.file_path, "/sample.wav");
  uint32_t now = 0;
  auto tick = [&] { service_sample_stretch(now += 2500); };
  tick();
  tick();
  assert(!asset.stretched);
  kp::storage_sd.mounted = true;
  tick();
  assert(!asset.stretched);
  available = 5 * 1024 * 1024;
  tick();
  assert(asset.stretched && sample_playback_view(slot).pcm == pcm.data());
  loop_playing = true;
  const auto partial = asset.stretch_position;
  tick();
  assert(asset.stretch_position == partial);
  loop_playing = false;
  for (auto pending : {&pad_repeat_active_mask, &sample_grid_loop_active_mask}) {
    *pending = true;
    tick();
    assert(asset.stretch_position == partial);
    *pending = false;
  }
  for (unsigned target : {6000,12000,24000,48000}) {
    assert(slot.playbackTempoQ8(target)==256 && !stretch_target_frames(slot,target));
  }
  for (unsigned target : {10000, 13000, 6500, 26000, 18000, 16000}) {
    bpm = target;
    for (int i = 0; i < 500 && !stretch_ready(slot, bpm); ++i) { tick(); }
    auto view = sample_playback_view(slot);
    assert(view.pitch == 256 && view.pcm != pcm.data());
    const unsigned effective = bpm==6500 || bpm==26000 ? 13000 : bpm==18000 ? 9000 : bpm;
    assert(view.frames == unsigned(round(pcm.size() * 12000.0 / effective)));
    assert(sample_playback_pitch(slot) == (effective*256+6000)/12000);
    unsigned cycles = 0;
    for (unsigned i = 1; i < view.frames; ++i) {
      if (view.pcm[i-1] <= 0 && view.pcm[i] > 0) { ++cycles; }
    }
    assert(std::abs(cycles * 48000.0 / view.frames - 440) < 1);
    assert(pcm == original);
  }
  // A second import must not evict the already playable first pad.
  auto* first_render = asset.stretched;
  auto second_pcm = original;
  sample_asset_t second_asset{};
  auto& second = sampler_pool_t::slot[1];
  second = slot;
  second.asset = &second_asset;
  second.pcm = second_asset.pcm = second_pcm.data();
  second_asset.references = 1;
  second_asset.frames = second.frames;
  second.source_bpm_x100 = 15000;
  strcpy(second.file_path, "/second.wav");
  stretch_preferred_pad = 1;
  for (int i = 0; i < 500 && !stretch_ready(second, bpm); ++i) {
    tick();
    assert(sample_playback_view(slot).pcm == first_render);
  }
  assert(stretch_ready(second, bpm) && sample_playback_view(second).pitch == 256);
  // When the preferred pad is too large, the smaller one still renders.
  bpm = 13000;
  available = 360000;
  for (int i = 0; i < 500 && !stretch_ready(slot, bpm); ++i) { tick(); }
  assert(stretch_ready(slot, bpm) && !second_asset.stretched);
  available = 5 * 1024 * 1024;
  for (int i = 0; i < 500 && !stretch_ready(second, bpm); ++i) { tick(); }
  assert(stretch_ready(slot, bpm) && stretch_ready(second, bpm));
  bpm = 32000;
  for (int i = 0; i < 500; ++i) { tick(); }
  assert(stretch_ready(slot, bpm) && stretch_ready(second, bpm));
  assert(sample_playback_view(second).frames == 180000);
  slot.start_frame = 4800;
  slot.end_frame = 48000;
  auto view = sample_playback_view(slot);
  assert(view.pcm == asset.stretched + 3600 && view.frames == 32400);
  assert(view.offset(960) == 720);
  slot.beat_sync_enabled = false;
  assert(sample_playback_view(slot).pcm == pcm.data() + 4800);
  tick();
  assert(!asset.stretched && asset.bytes() == pcm.size() * 2);
  assert(stretch_ready(second, bpm));
  second.beat_sync_enabled = false;
  tick();
  assert(!second_asset.stretched);
  // An unavailable SD pad must not block a factory sound, even when preferred.
  kp::storage_sd.mounted = false;
  strcpy(slot.file_path, "builtin:Fall_01.wav");
  slot.beat_sync_enabled = second.beat_sync_enabled = true;
  for (unsigned target : {13000, 10000}) {
    bpm = target;
    for (int i = 0; i < 500 && !stretch_ready(slot, bpm); ++i) { tick(); }
    assert(stretch_ready(slot, bpm) && !second_asset.stretched);
    assert(sample_playback_view(slot).pitch == 256);
  }
  auto* builtin_render = asset.stretched;
  kp::storage_sd.mounted = true;
  for (int i = 0; i < 500 && !stretch_ready(second, bpm); ++i) { tick(); }
  assert(stretch_ready(second, bpm) && asset.stretched == builtin_render);
  slot.beat_sync_enabled = second.beat_sync_enabled = false;
  tick();
  assert(!asset.stretched && !second_asset.stretched);

  // Simulate the voice read step on an unsaved recording and a synced pad.
  slot.start_frame = slot.end_frame = 0;
  slot.file_path[0] = 0;
  kp::storage_sd.mounted = false;
  for (unsigned source : {0u, 12000u}) {
    slot.source_bpm_x100 = source;
    for (bool sync : {false, true}) {
      slot.beat_sync_enabled = sync;
      bpm = source ? 13000 : 0;
      for (unsigned pitch : {128, 192, 271, 384, 512}) {
        slot.pitch_q8 = pitch;
        for (int i = 0; i < 1000 && !stretch_ready(slot, bpm); ++i) { tick(); }
        assert(stretch_ready(slot, bpm));
        const auto shifted = sample_playback_view(slot);
        const double duration = source && sync ? 4.0 * 120 / 130 : 4.0;
        const double actual = shifted.frames * 256.0 / shifted.pitch / 48000;
        assert(std::abs(actual - duration) <= 2.0 / 48000);
        unsigned cycles = 0;
        int previous = 0;
        for (uint64_t pos = 0; pos < uint64_t(shifted.frames) * 256; pos += shifted.pitch) {
          const int sample = shifted.pcm[pos >> 8];
          if (previous <= 0 && sample > 0) { ++cycles; }
          previous = sample;
        }
        assert(std::abs(cycles / actual - 440.0 * pitch / 256) < 2);
        assert(sample_playback_pitch(slot) == (source && sync ? 277 : 256));
      }
    }
  }
  // Speed and pitch cancel exactly, so the voice can read the original PCM.
  slot.pitch_q8 = 320;
  bpm = 15000;
  assert(sample_playback_view(slot).pcm == pcm.data());
  assert(sample_playback_view(slot).pitch == 320);
  tick();  // Tempo change debounce.
  tick();
  assert(!asset.stretched && original == pcm);

  // Encoder edits hold off work until Fn1. A cancelled audition must not
  // start later, even if a partially rendered buffer is still allocated.
  edit_pad = 0;
  slot.beat_sync_enabled = false;
  pitch_preview = pitch_preview_t::deferred;
  for (unsigned pitch : {271, 287, 304}) {
    slot.pitch_q8 = pitch;
    tick();
    assert(!asset.stretched && previews == 0);
  }
  assert(queue_pitch_preview());
  tick();
  assert(asset.stretched && !stretch_ready(slot, bpm));
  slot.hold_enabled = true;
  preview_edit_transport(false);
  assert(pitch_preview == pitch_preview_t::deferred);
  slot.hold_enabled = false;
  edit_synth_page = sustain_enabled = true;
  assert(queue_pitch_preview());
  preview_edit_transport(false);
  assert(pitch_preview == pitch_preview_t::deferred);
  edit_synth_page = sustain_enabled = false;
  const auto stopped = asset.stretch_position;
  tick();
  assert(asset.stretch_position == stopped && previews == 0);
  slot.pitch_q8 = 271;
  assert(queue_pitch_preview());
  preview_edit_transport(false); // One Shot survives a short tap.
  for (int i = 0; i < 500 && !previews; ++i) { tick(); }
  assert(previews == 1 && stretch_ready(slot, bpm));
  assert(sample_playback_view(slot).pitch == 271);
  const auto rendered = asset.stretched;
  assert(!queue_pitch_preview()); // Fn1 plays immediately from the cache.
  tick();
  assert(previews == 1 && asset.stretched == rendered);
  slot.pitch_q8 = 304;
  pitch_preview = pitch_preview_t::deferred;
  tick();
  assert(asset.stretched == rendered);
  available = 0;
  assert(queue_pitch_preview());
  tick();
  assert(previews == 1 && pitch_preview == pitch_preview_t::deferred);
  available = 5 * 1024 * 1024;
  assert(queue_pitch_preview());
  tick();
  edit_pad = -1;
  for (int i = 0; i < 500 && !stretch_ready(slot, bpm); ++i) { tick(); }
  assert(previews == 1 && stretch_ready(slot, bpm));
  slot.pitch_q8 = 256;
  tick();
  assert(!asset.stretched && original == pcm);

  // Do not render intermediate BPM values or a pending section choice.
  slot.beat_sync_enabled = second.beat_sync_enabled = true;
  slot.source_bpm_x100 = 12000;
  bpm = 11000;
  kp::storage_sd.mounted = true;
  tap_tempo_active = true;
  tick(); tick();
  tap_tempo_active = false;
  tempo_scope_pending = true;
  tick(); tick();
  tempo_scope_pending = false;
  assert(!asset.stretched && !second_asset.stretched);
  auto finish = [&] {
    for (unsigned ms = 0; tempo_lock.active() && ms < 5000; ms += 5) {
      assert(processing_screen_visible);
      service_tempo_pitch_lock(ms);
    }
    assert(!tempo_lock.active() && !processing_screen_visible);
  };
  loop_playing = true;
  begin_tempo_pitch_lock();
  assert(screens == 1 && !loop_playing && tempo_lock.total == 2);
  service_tempo_pitch_lock(5);
  assert(asset.stretch_position && !stretch_ready(slot, bpm));
  assert(!second_asset.stretched && closes == 0);
  finish();
  assert(closes == 1 && stretch_ready(slot, bpm) && stretch_ready(second, bpm));
  begin_tempo_pitch_lock();
  assert(screens == 1 && closes == 2 && !tempo_lock.active());
  // First pad fails SD validation. The remaining pad must still complete.
  strcpy(slot.file_path, "/first.wav");
  strcpy(second.file_path, "builtin:test");
  kp::storage_sd.mounted = false;
  bpm = 13500;
  begin_tempo_pitch_lock();
  finish();
  assert(!asset.stretched && stretch_ready(second, bpm));
  assert(!strcmp(status, "NO LOCK P9"));
  available = 0;
  bpm = 14000;
  begin_tempo_pitch_lock();
  finish();
  assert(!asset.stretched && !second_asset.stretched && !strcmp(status, "NO LOCK P9-10"));
  active_voice = true;
  begin_tempo_pitch_lock();
  finish();
  assert(tempo_lock.failed && closes == 5);
  active_voice = false;
  assert(original == pcm);

  second.beat_sync_enabled = false;
  slot.file_path[0] = 0;
  assert(tempo_needs_source_save(bpm));
  assert(!tempo_needs_source_save(slot.source_bpm_x100));
  slot.beat_sync_enabled = false;
  assert(!tempo_needs_source_save(bpm));
  slot.source_bpm_x100 = 0;
  assert(!pitch_needs_source_save(slot, 256));
  slot.pitch_q8 = 271;
  assert(pitch_needs_source_save(slot, 256));
  strcpy(slot.file_path, "builtin:Kick");
  assert(!pitch_needs_source_save(slot, 256));
  strcpy(slot.file_path, "/sampler/session/pad01.wav");
  assert(pitch_needs_source_save(slot, 256));
  kp::storage_sd.mounted = true;
  assert(!pitch_needs_source_save(slot, 256));
  strcpy(slot.file_path, "ktkit:1");
  strcpy(current_kit_path, "/sampler/kits/test.ktkit");
  assert(!pitch_needs_source_save(slot, 256));
  slot.file_path[0] = 0;
  edit_pad = 0;
  edit_original_pitch = 242;
  source_save = source_save_t::preview;
  ui_surface_exclusive = true;
  answer_source_save(true);
  assert(failures == 1 && source_save_active() && !processing_screen_visible);
  answer_source_save(false);
  assert(!source_save_active() && !ui_surface_exclusive && slot.pitch_q8 == 242);
  source_save = source_save_t::tempo;
  answer_source_save(false);
  assert(tempo_decision == -1);
  save_ok = true;
  source_save = source_save_t::tempo;
  answer_source_save(true);
  assert(tempo_decision == 1 && !source_save_active());
  source_save = source_save_t::commit;
  answer_source_save(true);
  assert(commits == 1 && !source_save_active());
  available = 5 * 1024 * 1024;
  strcpy(slot.file_path, "/sampler/projects/test_assets/pad01.wav");
  slot.hold_enabled = false;
  source_save = source_save_t::preview;
  answer_source_save(true);
  assert(pitch_preview == pitch_preview_t::requested);
  for (int i = 0; i < 500 && previews == 1; ++i) { tick(); }
  assert(previews == 2 && stretch_ready(slot, bpm));
  slot.hold_enabled = true;
  source_save = source_save_t::preview;
  answer_source_save(true);
  assert(previews == 2 && pitch_preview == pitch_preview_t::idle);
  slot.pitch_q8 = 256;
  tick(); // Resume the idle worker after the tempo change.
  tick();
  assert(!asset.stretched);

  // Fn1 on Time > Beat Point starts at the anchor relative to the trim,
  // retaining the entire source range for the cursor and live marking.
  edit_pad = 0;
  edit_timing_page = true;
  edit_param = 14;
  slot.start_frame = 480;
  slot.end_frame = 24000;
  slot.beat_anchor_enabled = true;
  slot.beat_anchor_frame = 2880;
  slot.loop_enabled = true;
  slot.loop_whole_sample = true;
  const auto prior = previews;
  preview_edit_transport(true);
  assert(preview_offset == 2400 && previews == prior);
  assert(edit_preview_source_start == 480 && edit_preview_source_end == 24000);
  assert(slot.playStart() == 480 && slot.beat_anchor_frame == 2880 && slot.loop_enabled);
  preview_offset = 0;
  slot.beat_anchor_enabled = false;
  preview_edit_transport(true);
  slot.beat_anchor_enabled = true;
  slot.reverse = true;
  preview_edit_transport(true);
  slot.reverse = false;
  edit_param = 3;
  preview_edit_transport(true);
  edit_timing_page = false;
  preview_edit_transport(true);
  assert(previews == prior + 4 && !preview_offset);
  edit_pad = -1;

  // Source Pad and two clipped ranges share a single render. Keep original
  // frame coordinates even for a slice that starts halfway into its asset.
  for (auto& pad : sampler_pool_t::slot) pad = {};
  slot.asset = &asset;
  slot.pcm = asset.pcm;
  slot.frames = asset.frames;
  slot.sample_rate = 48000;
  asset.references = 3;
  auto& third = sampler_pool_t::slot[2];
  second = third = slot;
  second.frames = third.frames = 96000;
  third.pcm += 96000;
  third.start_frame = 4800;
  third.end_frame = 91200;
  for (auto* pad : {&second, &third}) {
    pad->chop_group_id = 1;
    pad->chop_slice_count = 2;
    pad->chop_native_loop_msec = 4000;
    strcpy(pad->file_path,"/chop.wav");
  }
  edit_pad = -1;
  kp::storage_sd.mounted = false;
  available = 400000; // One render fits, two do not.
  auto probe = second;
  for (uint32_t native : {2000u,4000u,8000u}) {
    probe.chop_native_loop_msec = native;
    for (uint32_t target : {6500u,13000u,26000u}) assert(chop_tempo_for_beat(probe,target) == 277);
    assert(chop_tempo_for_beat(probe,12000) == 256);
  }
  // File metadata takes precedence over the length of a partial phrase.
  probe.source_bpm_x100 = 12000;
  probe.chop_native_loop_msec = 2970;
  assert(chop_tempo_for_beat(probe,13000) == 277);
  probe.chop_fit_q16 = 49152; // A prior FIT shortened the asset to 75%.
  assert(chop_tempo_for_beat(probe,16000) == 256);
  assert(chop_tempo_for_beat(probe,12000) == 192);
  assert(chop_tempo_for_beat(probe,18000) == 144);
  // Recalculate from each source, not from any previous rounded Q8 result.
  second.source_bpm_x100 = 12000;
  third.source_bpm_x100 = 9000;
  for (int pass=0; pass<3; ++pass) {
    for (unsigned target=12000; target<=18000; target+=50) update_chop_speeds(target);
    assert(second.chop_tempo_q8 == 192 && third.chop_tempo_q8 == 256);
    update_chop_speeds(13000);
    assert(second.chop_tempo_q8 == 277 && third.chop_tempo_q8 == 185);
    update_chop_speeds(12000);
    assert(second.chop_tempo_q8 == 256 && third.chop_tempo_q8 == 341);
  }
  second.source_bpm_x100 = third.source_bpm_x100 = 0;
  assert(retained_chop_duration(4000,8000,12000,12000)==4000);
  assert(retained_chop_duration(4000,7385,12000,13000)==3692);
  assert(retained_chop_duration(4000,7385,12000,6500)==3692);
  assert(retained_chop_duration(4000,2000,12000,12000)==2000);
  bpm = 13000;
  assert(fit_chop_groups_to_beat(true));
  auto* cache = asset.stretched;
  assert(cache && sample_playback_view(slot).pcm == pcm.data());
  assert(stretch_ready(second,bpm) && stretch_ready(third,bpm));
  assert(sample_playback_pitch(third)==277);
  auto clipped = sample_playback_view(third);
  assert(clipped.pitch == 256 && clipped.pcm == cache+stretch::map_frame(100800,192000,asset.stretched_frames));
  assert(clipped.pcm+clipped.frames == cache+stretch::map_frame(187200,192000,asset.stretched_frames));
  assert(clipped.offset(43200) == (clipped.frames+1)/2);
  unsigned waves = 0;
  for (unsigned i=1;i<clipped.frames;++i)
    if(clipped.pcm[i-1]<=0 && clipped.pcm[i]>0) ++waves;
  assert(std::abs(waves*48000.0/clipped.frames - 440)<1);
  assert(pcm==original);
  // An individual speed edit keeps adjacent slices on the shared cache.
  for (unsigned speed : {50u,200u}) {
    third.speed_percent = speed;
    assert(reserve_time_render(third,bpm) && finish_pad_render(third,bpm));
    const auto scaled = sample_playback_view(third);
    assert(asset.stretched == cache && sample_playback_view(second).pcm == cache);
    assert(third.slice_render.pcm == third.pcm && scaled.pitch == 256);
    assert(std::abs(scaled.frames - clipped.frames * 100.0 / speed) <= 2);
    assert(std::abs(scaled.offset(1200) - clipped.offset(1200) * 100.0 / speed) <= 2);
    assert(sample_playback_pitch(third) == (277 * speed + 50) / 100);
  }
  third.speed_percent = 100;
  assert(fit_chop_groups_to_beat(false) && !third.slice_render.stretched);
  assert(sample_playback_view(third).pcm == clipped.pcm && pcm == original);
  // One edited slice, one neutral neighbour, one shared original.
  third.pitch_q8 = 384;
  third.beat_anchor_enabled = true;
  third.beat_anchor_frame = third.start_frame + 1200;
  third.chop_slice_index = 1;
  assert(fit_chop_groups_to_beat(true));
  assert(asset.stretched == cache && sample_playback_view(second).pitch == 256);
  assert(sample_playback_pitch(third) == 277 && third.slice_render.stretched);
  auto shifted = sample_playback_view(third);
  assert(shifted.pitch == 384 && std::abs(shifted.frames/1.5 - clipped.frames) < 2);
  assert(std::abs(shifted.offset(1200)/1.5 - clipped.offset(1200)) < 2);
  waves = 0;
  for (unsigned i=1;i<shifted.frames;++i)
    if(shifted.pcm[i-1]<=0 && shifted.pcm[i]>0) ++waves;
  assert(std::abs(waves*48000.0*1.5/shifted.frames - 660)<2);
  // A copy is a raw trim with independent audio and a rebased Beat Point.
  auto& copy = sampler_pool_t::slot[3];
  assert(sampler_pool_t::clone(3,2));
  assert(copy.asset != third.asset && copy.pcm != third.pcm && !copy.isChopSlice());
  assert(copy.beatSyncAvailable() && copy.beat_sync_enabled && copy.source_bpm_x100 == 6000);
  assert(copy.pitch_q8 == 384 && !copy.slice_render.stretched && !copy.file_path[0]);
  assert(copy.beatAnchorValid() && copy.beat_anchor_frame == 1200 && copy.start_frame == 0);
  assert(copy.frames == third.playFrames() && !memcmp(copy.pcm,third.pcm+4800,copy.bytes()));
  assert(finish_pad_render(copy,bpm) && sample_playback_view(copy).pitch == 384);
  // Regular pads use the precise BPM ratio; slice tempo is rounded to Q8.
  assert(sample_playback_view(copy).frames == (86400*3/2*120 + 65)/130);
  assert(sample_playback_pitch(copy) == sample_playback_pitch(third));
  auto* before = third.pcm;
  third.pcm -= 100;
  assert(!stretch_ready(third,bpm));
  assert(fit_chop_groups_to_beat(true) && third.slice_render.pcm == third.pcm);
  assert(copy.pcm[0] == before[4800]);
  third.pcm = before;
  free(copy.asset->stretched); free(copy.pcm); copy = {};
  third.source_bpm_x100 = 12000;
  third.chop_fit_q16 = 49152;
  assert(sampler_pool_t::clone(3,2) && copy.source_bpm_x100 == 16000);
  free(copy.pcm); copy = {};
  third.source_bpm_x100 = 0;
  third.chop_fit_q16 = 65536;
  third.pitch_q8 = 256;
  assert(fit_chop_groups_to_beat(false) && !third.slice_render.stretched);
  assert(asset.stretched == cache && pcm == original);
  tick(); tick();
  assert(asset.stretched==cache);
  // Another slot must not retire the cache needed by the second slice.
  third.chop_tempo_q8 = 256;
  tick();
  assert(asset.stretched==cache && stretch_ready(second,bpm));
  assert(sample_playback_view(third).pcm==third.pcm+third.start_frame);
  third.chop_tempo_q8 = second.chop_tempo_q8;
  bpm = 6500;
  assert(fit_chop_groups_to_beat(false) && asset.stretched==cache);
  bpm = 12000;
  assert(fit_chop_groups_to_beat(false) && !asset.stretched);
  assert(sample_playback_view(third).pcm==pcm.data()+100800);
  bpm = 10000;
  available = 0;
  assert(!fit_chop_groups_to_beat(true));
  assert(!asset.stretched && sample_playback_pitch(third)==256 && sample_playback_view(third).pitch==256);
  available = 500000;
  begin_tempo_pitch_lock();
  finish();
  assert(stretch_ready(second,bpm) && stretch_ready(third,bpm));
  assert(sample_playback_view(third).pitch==256 && asset.stretched_frames>asset.frames);
  assert(pcm==original);
  bpm=12000;
  assert(fit_chop_groups_to_beat(true) && !asset.stretched);
  // A speed and pitch change can cancel the need for a render entirely.
  third.speed_percent = 200;
  third.pitch_q8 = 512;
  assert(reserve_time_render(third,bpm) && stretch_ready(third,bpm));
  assert(!third.slice_render.stretched && sample_playback_view(third).pitch==512);
  assert(sample_playback_pitch(third)==512);
  third.pitch_q8 = 384;
  assert(reserve_time_render(third,bpm) && finish_pad_render(third,bpm));
  assert(sample_playback_view(third).frames == third.playFrames()*3/4);
  assert(sample_playback_view(third).pitch == 384 && sample_playback_pitch(third)==512);
  assert(sampler_pool_t::clone(3,2) && copy.speed_percent==200 && !copy.slice_render.stretched);
  free(copy.pcm); copy = {};
  third.speed_percent = 100;
  // Two different pitches at native tempo still need separate renders.
  second.pitch_q8 = 128;
  third.pitch_q8 = 512;
  assert(fit_chop_groups_to_beat(true));
  assert(!asset.stretched && second.slice_render.stretched != third.slice_render.stretched);
  assert(sample_playback_view(second).frames == second.playFrames()/2);
  assert(sample_playback_view(third).frames == third.playFrames()*2);
  assert(sample_playback_pitch(second)==256 && sample_playback_pitch(third)==256);
  bpm = 13000;
  update_chop_speeds(bpm);
  begin_tempo_pitch_lock();
  finish();
  assert(stretch_ready(second,bpm) && stretch_ready(third,bpm));
  assert(sample_playback_pitch(second)==277 && sample_playback_pitch(third)==277);
  bpm = 12000;
  second.pitch_q8 = third.pitch_q8 = 256;
  assert(fit_chop_groups_to_beat(true));
  assert(!second.slice_render.stretched && !third.slice_render.stretched && pcm==original);
  available = 0;
  third.pitch_q8 = 512;
  assert(!fit_chop_groups_to_beat(false));
  assert(sample_playback_view(third).pitch==256 && sample_playback_pitch(third)==256);
  assert(!sampler_pool_t::clone(3,2) && !copy.isValid() && third.asset==&asset);

}
'''
with tempfile.TemporaryDirectory() as directory:
    binary = Path(directory) / "test"
    subprocess.run(["c++", "-std=c++17", "-I", str(root), "-x", "c++", "-", "-o", str(binary)],
                   input=source, text=True, check=True)
    subprocess.run([str(binary)], check=True)
print("PASS: 50/200% speed, independent slice pitch, copy, offline stretch, shared Chop source, tempo folding, pitch, memory, playback, tempo batches and save confirmation")
