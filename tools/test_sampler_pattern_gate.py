"""Exercise FREE OFF gesture and pattern releases with a simulated millisecond clock."""
from pathlib import Path
import subprocess
import tempfile

app = (Path(__file__).resolve().parents[1] / "main/sampler/sampler_app.cpp").read_text()


def section(start, end):
    a = app.index(start)
    return app[a:app.index(end, a)]


source = r'''
#include <algorithm>
#include <cassert>
#include <cstdint>
namespace def::pad { constexpr int pad_count = 12; }
enum class performance_page_t { bass, melody, chord, max };
performance_page_t current_page;
struct { uint32_t now; uint32_t millis() { return now; } } M5;
uint32_t loop_length_msec = 4000;
uint32_t loop_quantize_steps() { return 32; }
int synth_sounding_layer[3][12];
bool loop_is_muted(performance_page_t, int) { return false; }
bool performance_page_part_muted(performance_page_t) { return false; }
void release_other_chord_roots(int) {}
void request_pad_state_draw(int) {}
int playing = -1;
void release_synth_trigger(performance_page_t, int pad, int) {
  assert(playing == pad);
  playing = -1;
}
''' + section("struct pattern_play_state_t {", "static uint8_t bass_imported_root_note") + section(
    "static uint32_t loop_quantize_step_ms(uint32_t length_ms)\n{", "static uint32_t loop_base_grid_pos_ms"
) + r'''
void trigger_synth_pad(performance_page_t page, int pad, int, bool, int) {
''' + section("  // A short pattern gate belongs", "  if (page == performance_page_t::bass") + r'''
  playing = pad;
}
''' + section("static void select_pattern_root(", "static void trigger_loop_event(") + r'''
void tick(performance_page_t page, uint32_t now) {
''' + section("static void service_part_pattern(", "  if (free_play_for(page) || !pattern.has_saved_phrase").split("{", 1)[1] + r'''
}
void pattern_off(performance_page_t page) {
  auto& pattern = part_pattern[(int)page];
  int pad;
''' + section("        pattern.phrase_source = -1;", "      } else if (!loop_is_muted(event.page, event.pad))") + r'''
  release_synth_trigger(page, pad, 4);
}
int main() {
  for (auto page : {performance_page_t::bass, performance_page_t::melody, performance_page_t::chord}) {
    current_page = page;
    auto& p = part_pattern[(int)page];
    auto step = [&] {
      p.phrase_voice = p.phrase_source = 2;
      trigger_synth_pad(page, 2, 0, false, 100);
    };
    for (uint16_t layer : {0, 42}) {
      step();
      pattern_off(page); // Pattern-only staccato is unchanged.
      assert(playing == -1);
      for (uint32_t start : {1000u, UINT32_MAX - 40u}) {
        step();
        M5.now = start;
        select_pattern_root(page, 3, 0, 100, layer, true);
        M5.now += 2;
        pattern_off(page);
        tick(page, start + 124);
        assert(playing == 3);
        tick(page, start + 125);
        assert(playing == -1);
      }
      step();
      M5.now = 3000;
      select_pattern_root(page, 3, 0, 100, layer, true);
      tick(page, 3200);
      assert(playing == 3); // A longer gate still waits for the pattern Off.
      M5.now = 3201;
      pattern_off(page);
      assert(playing == -1);
      step();
      select_pattern_root(page, 3, 0, 100, layer, true);
      pattern_off(page);
      step();
      tick(page, 3500);
      assert(playing == 2); // An old timer cannot cut the next step.
      pattern_off(page);
      assert(playing == -1);
      M5.now = 4000;
      pattern_play_short(page, 4, 100);
      tick(page, 4124);
      assert(playing == 4);
      tick(page, 4125);
      assert(playing == -1);
    }
  }
}
'''
with tempfile.TemporaryDirectory() as tmp:
    binary = Path(tmp) / "gate"
    subprocess.run(["c++", "-std=c++17", "-x", "c++", "-", "-o", str(binary)],
                   input=source, text=True, check=True)
    subprocess.run([str(binary)], check=True)
print("PASS: FREE OFF gesture minimum, pattern staccato, replacement and timer wrap")
