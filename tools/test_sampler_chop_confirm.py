"""Host checks for CHOP confirmation, overwrite protection and pitch lock."""
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
src = root / "main/sampler"
app = (src / "sampler_app.cpp").read_text()


def block(start, end):
    i = app.index(start)
    return app[i:app.index(end, i)]


prompt = block("static fn_action_style_t fn_action_style(int fn)", "  if (fn == 0) { return {}; }")
assert 'return { "Back", menu_back_label_color, menu_back_bg };' in prompt
commit = block("static bool chop_edit_sample(", "static void handle_edit_function_pad(")
assert commit.index("stretch::render_hop") < commit.index("adoptChopPcm") < commit.index("loop_events.erase")
assert commit.index("adoptChopPcm") < commit.index("prepare_pad_for_new_sample")
assert "semitone_shift" not in commit and "source_q16" not in commit
assert "edit_chop_preview_pitch_q8" not in app
code = r"""
#include "sampler_stretch.hpp"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <vector>
using namespace sampler_ns;
""" + block("struct chop_prompt_t {", "static bool sampler_menu_is_japanese") + r"""
static uint32_t now, fn_modal_release_mask;
static bool fn_pressed[3], processing_screen_visible;
static unsigned occupied, commits;
static bool fit;
static constexpr unsigned chop_tempo_color = 1, button_green_label = 2;
enum class hold_progress_kind_t { chop_overwrite };
uint32_t performance_event_time() { return now; }
unsigned chop_occupied_pads() { return occupied; }
bool chop_edit_sample(bool value) { ++commits; fit = value; return true; }
void request_fn_draw(int) {}
void request_edit_target_draw() {}
void update_all_leds() {}
void request_wave_draw() {}
void draw_all() {}
void show_status_message(const char*, int, bool) {}
void cancel_hold_progress(hold_progress_kind_t) {}
void begin_hold_progress(hold_progress_kind_t, uint32_t, uint32_t, unsigned,
                         const char*, const char*) {}
""" + block("static void handle_chop_choice(", "static void handle_fn_button(") + r"""
void open(unsigned count, bool can_fit) {
  occupied = count;
  chop_prompt = {};
  chop_prompt.active = chop_prompt.opening = true;
  chop_prompt.fit = can_fit;
  chop_prompt.occupied = count;
  fn_modal_release_mask = 0;
  handle_chop_choice(1, true);
  now += 999;
  handle_chop_choice(1, false);
  assert(chop_prompt.active && !chop_prompt.opening && chop_prompt.held == -1);
}
void hold(int fn, unsigned ms) {
  handle_chop_choice(fn, true);
  now += ms;
  handle_chop_choice(fn, false);
}
struct { void delay(int) {} } M5;
void draw_recording_processing_frame(const char*) {}
bool abort_chop() { return false; }
bool verify_pitch(unsigned bpm) {
  constexpr uint32_t source_frames = 96000, start = 32, source_head_start = 0,
                     plan_head_preroll = start;
  const uint32_t working_frames = (source_frames * 120 + bpm/2) / bpm;
  std::vector<int16_t> input(source_frames + start);
  struct Source { int16_t* pcm; unsigned sample_rate; } source{input.data(), 48000};
  for (unsigned i = 0; i < input.size(); ++i)
    input[i] = std::round(18000 * std::sin(2 * 3.141592653589793 * 440 * i / 48000));
  auto* working = (int16_t*)malloc((working_frames + start) * sizeof(int16_t));
""" + block("    memcpy(working, source.pcm + source_head_start", "    plan_pcm = working +") + r"""
  assert(!memcmp(working, input.data(), start*sizeof(int16_t)));
  unsigned first = 0, last = 0, n = 0;
  for (unsigned i = start+1; i < working_frames+start; ++i) {
    if (working[i-1] <= 0 && working[i] > 0) {
      if (!n++) first = i;
      last = i;
    }
  }
  const double hz = 48000. * (n-1) / (last-first);
  printf("120 -> %u BPM: %.3f Hz\n", bpm, hz);
  free(working);
  return std::abs(hz - 440) < 1.;
}
int main() {
  open(1, true);
  hold(0,499); hold(1,499);
  assert(!commits && chop_prompt.active);
  handle_chop_choice(0,true);
  now += 520;
  handle_chop_choice(2,true);
  assert(!commits && !chop_prompt.active && (fn_modal_release_mask & 1));
  open(3,true); hold(0,500);
  assert(commits == 1 && fit);
  open(0,false); hold(0,800);
  assert(commits == 1 && chop_prompt.active);
  hold(1,20);
  assert(commits == 2 && !fit);
  open(0,true); occupied = 2; hold(1,20);
  assert(commits == 2 && chop_prompt.active);
  hold(1,500);
  assert(commits == 3 && !fit);
  open(0,true); hold(0,30);
  assert(commits == 4 && fit);
  assert(verify_pitch(130) && verify_pitch(110));
}
"""
with tempfile.TemporaryDirectory() as tmp:
    exe = Path(tmp) / "chop"
    subprocess.run(["c++", "-std=c++17", "-I", str(src), "-x", "c++", "-", "-o", str(exe)],
                   input=code, text=True, check=True)
    subprocess.run([str(exe)], check=True)
print("PASS: CHOP release, Back, hold threshold, empty pads, FIT availability and pitch")
