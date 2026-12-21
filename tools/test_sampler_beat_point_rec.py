#!/usr/bin/env python3
"""Exercise the firmware Beat Point scheduler with a simulated input clock."""
import pathlib
import subprocess
import tempfile
from test_sampler_pcm_render import ROOT, function

source = (ROOT / "main/sampler/sampler_app.cpp").read_text()
record = function(source, "static void loop_record_pad(int pad)")

harness = r"""
#include <algorithm>
#include <cassert>
#include <cstdint>
struct sample_slot_t {
  uint32_t beat_anchor_frame = 2920, sample_rate = 48000;
  bool hold_enabled = false, loop_enabled = false;
  uint32_t playFrames() const { return 12000; }
  bool isValid() const { return true; }
  bool beatAnchorValid() const { return true; }
  uint32_t playStart() const { return 1000; }
};
namespace sampler_pool_t { sample_slot_t slot[1]; }
struct { uint32_t time = 10000; uint32_t millis() const { return time; } } M5;
uint32_t loop_length_msec = 2000, steps = 32, loop_swing_amount = 0;
uint16_t pitch = 256, tune = 4096;
uint32_t current_pos;
uint32_t loop_record_pos_ms(uint32_t edge) { return (current_pos + edge - M5.time) % loop_length_msec; }
uint32_t loop_quantize_steps() { return steps; }
uint16_t sample_playback_pitch(const sample_slot_t&) { return pitch; }
uint16_t sample_synth_pitch_scale_q12(const sample_slot_t&) { return tune; }
constexpr uint32_t loop_live_min_gate_ms = 16;
uint32_t loop_deferred_live_due_ms[1], loop_deferred_live_pos_ms[1], loop_live_min_gate_until[1];
uint32_t loop_deferred_live_start_frame[1], frame;
bool loop_deferred_live_pad[1], sample_voice_live[1];
uint16_t loop_deferred_live_layer[1], sample_sounding_layer[1];
void arm_live_chop_override(int) {}
void play_sample_once(int, uint32_t offset) { frame = offset; }
"""
for signature in (
    "static uint32_t loop_base_grid_pos_ms(",
    "static uint32_t loop_quantize_grid_pos_ms(uint32_t index, uint32_t length_ms,\n                                          uint32_t steps, uint8_t swing_amount)\n{",
    "static uint32_t loop_quantize_grid_pos_ms(uint32_t index, uint32_t length_ms,\n                                          uint32_t steps)\n{",
    "static uint32_t loop_forward_distance_ms(",
    "static uint32_t sample_anchor_preroll_ms(",
    "static uint32_t beat_point_grid(",
    "static uint32_t play_beat_point_pad(",
):
    harness += function(source, signature) + "\n"

harness += r"""
namespace def::pad { constexpr unsigned pad_count = 1; }
enum class loop_event_type_t { note_on };
struct event_t { uint8_t pad; loop_event_type_t type; uint32_t at; uint16_t layer; };
#include <vector>
std::vector<event_t> loop_events;
uint32_t edge, loop_prev_pos_ms, loop_start_msec;
uint16_t loop_live_release_layer[1], loop_active_layer[1], loop_deferred_note_on_layer[1], loop_layer_seq=7;
bool loop_playing=true, loop_length_fixed=true, loop_record_enabled=true;
uint32_t performance_event_time() { return edge; }
void set_loop_live_release_pending(uint8_t,bool) {}
void loop_start_length_capture(uint32_t) { assert(false); }
void loop_transport_started_visual() {}
void play_audio_beat_at(uint32_t) {}
bool record_sample_repeat_stop(uint8_t,uint32_t) { assert(false); return false; }
uint32_t loop_record_note_on_pos_ms(uint32_t,bool,bool*) { assert(false); return 0; }
bool loop_deferred_grid_is_still_ahead(uint32_t) { assert(false); return false; }
void trigger_loop_event(event_t,bool) { assert(false); }
void push_loop_event(uint8_t p,loop_event_type_t t,uint32_t at,uint16_t l) {
  loop_events.push_back({p,t,at,l});
}
"""
harness += record + "\n"
harness += r"""
enum class performance_page_t { sample, chord };
performance_page_t pad_repeat_page[1] = {performance_page_t::sample};
uint32_t pad_repeat_next_msec[1], pad_repeat_start_msec[1];
uint16_t pad_repeat_last_layer[1];
bool performance_pad_has_sound(performance_page_t, uint8_t) { return true; }
void release_other_chord_roots(uint8_t) {}
void trigger_synth_pad(performance_page_t,uint8_t,int,bool) { assert(false); }
uint8_t chord_flags_from_pressed() { return 0; }
void push_loop_event(performance_page_t,uint8_t p,loop_event_type_t t,uint32_t at,uint16_t l,uint8_t) {
  push_loop_event(p,t,at,l);
}
"""
for signature in ("static void schedule_pad_repeat(", "static void trigger_pad_repeat(",
                  "static void loop_record_pad_repeat("):
    harness += function(source, signature) + "\n"

harness += r"""
uint32_t tap(uint32_t press, uint32_t age, uint16_t layer) {
  current_pos = (press + age) % loop_length_msec;
  return play_beat_point_pad(0, press, layer);
}
int main() {
  auto& slot = sampler_pool_t::slot[0];
  const auto page = performance_page_t::sample;
  // KANTAN_01 VOICE 1. The press sounds at the anchor; subsequent pulses
  // sound before their recorded beat, including the loop head and half-grid.
  slot.sample_rate = 32000;
  slot.beat_anchor_frame = slot.playStart() + 1824;
  trigger_pad_repeat(page, 0, 0);
  assert(frame == 1824);
  for (uint32_t gap : {12u, 57u, 108u, 216u}) {
    const uint32_t previous = 2000-gap;
    schedule_pad_repeat(0, previous, gap);
    const uint32_t start = pad_repeat_start_msec[0];
    assert(previous < start && start <= 2000 && pad_repeat_next_msec[0] == 2000);
    for (uint32_t tick=start; tick<=2000; ++tick) {
      trigger_pad_repeat(page, 0, 2000-tick);
      assert(frame + (2000-tick)*32 == 1824);
      loop_record_pad_repeat(page, 0, tick, true, 0, 2000-tick);
      assert(loop_events.back().at == 0 && frame + (2000-tick)*32 == 1824);
    }
  }
  loop_events.clear();
  slot.sample_rate = 48000;
  slot.beat_anchor_frame = slot.playStart() + 1920;
  assert(tap(1015, 0, 1) == 1000 && frame == 1920);
  assert(tap(1026, 0, 2) == 1063 && frame == 3 * 48);
  assert(!loop_deferred_live_pad[0] && sample_sounding_layer[0] == 2);
  // Edge handling happened after the intended grid: start at the point now.
  assert(tap(1026, 40, 3) == 1063 && frame == 1920);
  assert(tap(1980, 0, 4) == 0 && frame == 20 * 48);
  slot.beat_anchor_frame = 1000 + 5 * 48;
  slot.hold_enabled = true;
  assert(tap(1026, 0, 5) == 1063 && loop_deferred_live_pad[0]);
  assert(loop_deferred_live_pos_ms[0] == 1058 && loop_deferred_live_due_ms[0] == M5.time + 32);
  assert(loop_live_min_gate_until[0] > M5.time + 37 && loop_deferred_live_layer[0] == 5);
  edge = M5.time - 5;
  current_pos = 1031;
  loop_record_pad(0);
  assert(loop_events.back().at == 1063 && loop_deferred_live_pos_ms[0] == 1058);
  assert(loop_deferred_live_layer[0] == loop_events.back().layer);
  edge = M5.time;
  current_pos = 1010;
  loop_record_pad(0);
  assert(loop_events.back().at == 1000 && frame == 240 && !loop_deferred_live_pad[0]);
  loop_playing = false;
  loop_record_pad(0);
  assert(loop_events.back().at == 0 && frame == 240);
  // Real swung grid, not an unswung nominal step.
  loop_swing_amount = 100;
  assert(tap(1026, 0, 6) == 1083);
  // Every millisecond of the loop, including its boundary: the target is a
  // real grid, the voice starts no later than that grid and never past Beat Point.
  for (uint32_t count : {8,16,32,64,128}) for (uint32_t swing : {0,50,100}) {
    steps = count; loop_swing_amount = swing;
    for (uint32_t lead : {0,5,40,80}) for (uint32_t press=0; press<2000; ++press) {
      slot.beat_anchor_frame = 1000 + lead * 48;
      uint32_t prev = 0, next = 2000;
      for (uint32_t i=1; i<count; ++i) {
        uint32_t g = loop_base_grid_pos_ms(i,2000,count,swing);
        if (g>press) { next=g; break; }
        prev=g;
      }
      const bool late = press-prev <= std::min(15u,(next-prev)/4);
      const uint32_t until = late ? 0 : next-press;
      const auto target = tap(press,0,7);
      assert(target==(late ? prev : next%2000));
      if (loop_deferred_live_pad[0]) {
        assert(loop_deferred_live_due_ms[0]-M5.time+lead==until);
        assert((loop_deferred_live_pos_ms[0]+lead)%2000==target);
      } else {
        assert(frame<=lead*48 && (lead*48-frame)==until*48);
      }
    }
  }
}
"""
with tempfile.TemporaryDirectory(prefix="kt-beat-point-") as directory:
    binary = pathlib.Path(directory) / "check"
    subprocess.run(["c++", "-std=c++17", "-O2", "-x", "c++", "-", "-o", str(binary)],
                   input=harness, text=True, check=True)
    subprocess.run([str(binary)], check=True)
print("PASS: Beat Point attack offsets, REC target, delayed edges, Hold and swung loop boundaries")
