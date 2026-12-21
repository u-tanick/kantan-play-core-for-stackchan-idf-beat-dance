"""Run the firmware's MIX controls and project metadata on a host clock."""
from pathlib import Path
import subprocess
import tempfile

from test_sampler_pcm_render import function

root = Path(__file__).resolve().parents[1]
app = (root / "main/sampler/sampler_app.cpp").read_text()
include = next((root / ".pio/libdeps").glob("sampler*/ArduinoJson/src/ArduinoJson.h")).parent


def span(start, end):
    i = app.index(start)
    return app[i:app.index(end, i)]


for action in ("activate_loop_section", "delete_active_loop_section_now"):
    body = function(app, "static void " + action + "(")
    assert body.index("previous_mix = active_mix()") < body.index("current_loop_section =") < body.index("apply_mix_changes(previous_mix)")
    assert "cancel_mixer_gestures()" in body
assert "added.mix = source.mix;" in app
assert "mixer_pending_snapshot" not in app and "reset_mixer_mix" not in app
assert 'write_mix(section["mixer"].to<JsonObject>(), section_data.mix)' in app
assert 'section_data.mix = read_mix(stored_section["mixer"].as<JsonObjectConst>(), legacy_mix)' in app
assert 'd.drawString("S1-S4"' in app

source = r'''
#include <ArduinoJson.h>
#include <algorithm>
#include <cassert>
#include <cstdio>
#include <string>
namespace def::pad { constexpr int pad_count = 12; }
struct { unsigned now = 0; unsigned millis() { return now; } } M5;
struct { unsigned press_msec; bool pressed; } pads[12];
enum class motion_yaw_owner_t { mixer };
enum class hold_progress_kind_t { mix_save };
void motion_yaw_end(motion_yaw_owner_t) {}
void motion_yaw_begin(motion_yaw_owner_t, unsigned) {}
bool holding = false;
void cancel_hold_progress(hold_progress_kind_t) { holding = false; }
void begin_hold_progress(hold_progress_kind_t, unsigned, unsigned, unsigned, const char*, const char*) { holding = true; }
void update_pad_led(int) {}
void request_pad_draw(int) {}
void request_wave_draw() {}
void request_all_fn_draw() {}
void request_grid_draw() {}
void update_all_leds() {}
void present_mixer_meter(int) {}
static uint8_t display_order_to_pad(uint8_t order) { return order; }
uint8_t pad_display_number(uint8_t pad) { return pad + 1; }
''' + span("enum class mixer_part_t", "static constexpr const char* mixer_part_labels") + span(
    "static constexpr uint8_t mixer_part_pad_numbers", "enum class loop_event_type_t"
) + r'''
struct { section_mix_t mix; } loop_sections[4];
uint8_t current_loop_section = 0, loop_section_count = 1;
unsigned mute_changes = 0, level_changes = 0;
void apply_mixer_mute(mixer_part_t, bool) { ++mute_changes; }
void apply_mixer_part(mixer_part_t) { ++level_changes; }
''' + function(app, 'static section_mix_t& active_mix(') + function(app, 'static void cancel_mixer_gestures(') + function(
    app, 'static void mixer_clear_applied_snapshot('
) + span("static void set_mixer_part_muted(mixer_part_t part, bool muted)\n{", "static void mixer_set_active(bool active)\n{") + span(
    'static void mixer_pad_press(int pad)\n{', 'static void set_performance_page('
) + span("static void write_mix(", "static bool save_kit_to_storage(") + r'''
void press(int n) {
  pads[n-1] = { M5.now, true };
  mixer_pad_press(n-1);
}
void release(int n, unsigned ms) {
  M5.now += ms;
  pads[n-1].pressed = false;
  mixer_pad_release(n-1);
}
void tap(int n, unsigned ms=30) { press(n); release(n,ms); }
int main() {
  mixer_active = true;
  press(8); assert(!holding && !mixer_pad_armed[7]); release(8,500);
  tap(1);
  press(3); mixer_volume_add(-6); release(3,60);
  assert(active_mix().muted[0] && active_mix().volume[2]==70);
  tap(9,420);
  assert(mixer_snapshot[0].valid && active_mix().scene==0);
  loop_section_count=3; current_loop_section=1;
  press(9);
  assert(!active_mix().muted[0] && active_mix().volume[2]==100);
  mute_changes=level_changes=0;
  release(9,419);
  assert(mute_changes==1 && level_changes==1);
  assert(active_mix().muted[0] && active_mix().volume[2]==70 && active_mix().scene==0);
  tap(9); assert(mute_changes==1 && level_changes==1);
  tap(1); assert(active_mix().scene==-1 && loop_sections[0].mix.muted[0]);
  tap(9,500); // overwriting A must not change S1
  assert(loop_sections[0].mix.scene==-1 && loop_sections[0].mix.muted[0]);
  tap(8,419); assert(loop_sections[0].mix.muted[0]);
  press(8); cancel_mixer_gestures(); release(8,600);
  assert(!holding && loop_sections[0].mix.muted[0]);
  tap(8,420);
  for(int i=0;i<3;++i) assert(!loop_sections[i].mix.muted[0] && loop_sections[i].mix.volume[2]==70);
  assert(loop_sections[3].mix.volume[2]==100);
  tap(2); assert(!loop_sections[0].mix.muted[1]);
  JsonDocument doc, loaded;
  write_mix(doc["mix"].to<JsonObject>(),active_mix());
  auto scene=doc["scenes"].to<JsonArray>().add<JsonObject>();
  scene["valid"]=true;
  write_mix(scene,mixer_snapshot[0].mix);
  std::string text;
  serializeJson(doc,text);
  assert(!deserializeJson(loaded,text));
  mixer_snapshot[0]={};
  load_project_mixes(loaded.as<JsonObjectConst>());
  assert(mixer_snapshot[0].valid && mixer_snapshot[0].mix.volume[2]==70);
  auto legacy=read_mix(loaded["mix"].as<JsonObjectConst>());
  auto restored=read_mix(JsonObjectConst{},legacy);
  assert(restored.muted[1] && restored.volume[2]==70 && restored.scene==-1);
  assert(read_mix(JsonObjectConst{}).volume[0]==100);
}
'''
with tempfile.TemporaryDirectory() as tmp:
    binary = Path(tmp) / 'test'
    subprocess.run(['c++','-std=c++17','-I',str(include),'-x','c++','-','-o',str(binary)],
                   input=source, text=True, check=True)
    subprocess.run([str(binary)],check=True)
print('PASS: section levels, scene recall/save, Apply hold guard, legacy and JSON roundtrip')
