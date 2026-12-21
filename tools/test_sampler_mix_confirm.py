"""Run the Sampler SOUND move/mix decision paths with simulated pads."""
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
app = (root / 'main/sampler/sampler_app.cpp').read_text()
pool = (root / 'main/sampler/sampler_pool.cpp').read_text()


def block(start, end):
    i = app.index(start)
    return app[i:app.index(end, i)]


reserve = pool[pool.index("bool sampler_pool_t::loadMixedPcm"):pool.index("bool sampler_pool_t::loadPcmOwnedPreserved")]
assert reserve.index("if (!asset)") < reserve.index("erase(from)") < reserve.index("erase(to)")
assert "sampler_pool_t::erase(from)" not in block("static bool sample_mix_to_pad(", "static bool beat_move_to_empty(")
assert 'if (sample_mix_prompt.active()) { answer_sample_mix(fn == 1); }' in app
assert 'pads[src].pressed = pads[target].pressed = false;' in app
code = r'''
#include <cassert>
#include <cstdint>
#include <cstdio>
namespace def::pad { constexpr int pad_count = 12; }
enum class performance_page_t { sample, drum };
enum class sampler_mode_t { mode_sound };
auto current_page = performance_page_t::sample, sample_move_source_page = current_page;
auto current_mode = sampler_mode_t::mode_sound;
struct Slot {
  bool pressed = true;
  uint32_t waveform_revision = 1;
  bool isValid() const { return waveform_revision != 0; }
} pads[12];
namespace sampler_pool_t { Slot slot[12]; }
namespace beat_pool_t { Slot slot[12]; }
bool processing_screen_visible, ui_surface_exclusive;
int sample_move_source_pad, sample_edit_pending_pad, sample_edit_armed_pad;
int sample_move_copy_source_pad, sample_move_copy_target_pad;
unsigned mixed_count, moved_count, saves, beat_count;
void save_resume_kit() { ++saves; }
void draw_all() {}
void update_all_leds() {}
void request_header_draw() {}
void request_wave_draw() {}
void request_pad_draw(int) {}
bool sampler_menu_is_japanese() { return false; }
void show_status_message(const char*, int, bool) {}
unsigned pad_display_number(int n) { return n+1; }
bool sample_mix_to_pad(int a, int b) { assert(a==1 && b==3); ++mixed_count; return true; }
bool sample_move_to_empty(int,int) { ++moved_count; return true; }
bool beat_mix_to_pad(int,int) { ++beat_count; return true; }
bool beat_move_to_empty(int,int) { return true; }
''' + block('struct sample_mix_prompt_t {', 'static sample_mix_prompt_t sample_mix_prompt;') + r'''
sample_mix_prompt_t sample_mix_prompt;
void ask_sample_mix(int a, int b) {
  sample_mix_prompt = {a,b,1,1};
  sample_move_source_pad = -1;
  ui_surface_exclusive = true;
}
''' + block('static void answer_sample_mix(bool confirm)', 'static bool begin_sample_move_immediately(') + r'''
int fn_to_button(int fn) { return (2-fn)*5+4; }
namespace bb { constexpr uint32_t ENC2_PUSH = 0x20000000, SIDE_2 = 0x10000; }
struct { bool active; } loop_clear_prompt;
bool saving;
int loop_answer, save_answer;
bool source_save_active() { return saving; }
void answer_loop_clear(bool ok) { loop_clear_prompt.active = false; loop_answer = ok ? 1 : -1; }
void answer_source_save(bool ok) { saving = false; save_answer = ok ? 1 : -1; }
uint32_t menu_consumed_release_mask;
void press(uint32_t pressed_edge) {
''' + block('  if (loop_clear_prompt.active || sample_mix_prompt.active() || source_save_active()) {\n', '  if (tempo_lock.active()) {') + r'''
}
int main(){
  const auto ok = 1u << fn_to_button(1), back = 1u << fn_to_button(2);
  auto start = [] {
    sample_move_source_pad = 1;
    assert(execute_sample_move_or_mix(3));
    assert(sample_mix_prompt.active() && ui_surface_exclusive);
  };
  start();
  press(1u << fn_to_button(0));
  assert(sample_mix_prompt.active() && !mixed_count && !saves);
  press(back);
  assert(!sample_mix_prompt.active() && !ui_surface_exclusive && !mixed_count && !saves);
  start(); press(ok | back);
  assert(!mixed_count && !saves);
  start(); sampler_pool_t::slot[3].waveform_revision++;
  press(ok);
  assert(!mixed_count && !saves);
  sampler_pool_t::slot[3].waveform_revision = 1;
  start(); press(ok); press(ok);
  assert(mixed_count==1 && saves==1 && (menu_consumed_release_mask & ok));
  start(); press(bb::ENC2_PUSH | back);
  assert(!sample_mix_prompt.active() && mixed_count==1);
  start(); press(bb::ENC2_PUSH);
  assert(mixed_count==2 && saves==2 && (menu_consumed_release_mask & bb::ENC2_PUSH));
  loop_clear_prompt.active = true;
  press(0); // Release of the opening press is not a new edge.
  assert(loop_clear_prompt.active && !loop_answer);
  press(bb::ENC2_PUSH);
  assert(loop_answer==1);
  loop_clear_prompt.active = true;
  press(bb::ENC2_PUSH | back);
  assert(loop_answer==-1);
  saving = true;
  press(bb::ENC2_PUSH);
  assert(save_answer==1);
  saving = true;
  press(bb::ENC2_PUSH | bb::SIDE_2);
  assert(save_answer==-1);
  sampler_pool_t::slot[3].waveform_revision = 0;
  sample_move_source_pad = 1;
  assert(execute_sample_move_or_mix(3) && moved_count==1 && !sample_mix_prompt.active());
  assert(sample_move_copy_source_pad==1 && sample_move_copy_target_pad==3);
  sample_move_source_page = performance_page_t::drum;
  sample_move_source_pad = 1;
  assert(execute_sample_move_or_mix(3) && beat_count==1 && !sample_mix_prompt.active());
}
'''
with tempfile.TemporaryDirectory() as tmp:
    exe = Path(tmp) / 'mix'
    subprocess.run(['c++', '-std=c++17', '-x', 'c++', '-', '-o', exe], input=code, text=True, check=True)
    subprocess.run([exe], check=True)
print('PASS: dial OK for loop/mix/save, Back priority, stale destination, one OK, Move/Copy and Beat')
