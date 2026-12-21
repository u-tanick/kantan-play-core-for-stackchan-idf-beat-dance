#!/usr/bin/env python3
"""Guard Music Setting navigation and immediate Groove resume persistence."""

import re
import subprocess
import tempfile

from test_sampler_pcm_render import ROOT, function


source = (ROOT / "main/sampler/sampler_app.cpp").read_text()

def labels(page):
    items = source.split(f"menu_{page}_items[] = {{", 1)[1].split("};", 1)[0]
    return re.findall(r'\{ "([^"]+)"', items)


assert labels("music") == ["Tempo (BPM)", "Grid / Swing", "Select Beat", "Key / Scale", "Music Track"]
assert labels("grid_swing") == ["Note Grid", "Swing"]
assert labels("beat_tempo_change") == ["Set BPM", "Tempo Half", "Tempo Double"]
assert labels("loop_bgm")[:2] == ["Select Beat", "Select Kit"]
assert 'if (item.child == menu_page_t::beat_select) { beat_select_parent = menu_page; }' in source
confirm = function(source, "static void begin_pending_beat_load(")
assert "menu_cursor = (size_t)beat_rec_load_mode_t::follow_new_beat;" in confirm
assert "execute_pending_beat_load(beat_rec_load_mode_t::follow_new_beat);" in confirm
load_beat = function(source, "static void execute_pending_beat_load(")
assert "menu_page = menu_parent_page(menu_page_t::beat_select)" in load_beat
assert "menu_cursor = menu_parent_cursor(menu_page_t::beat_select)" in load_beat
assert 'return {"Tempo", button_orange, V::none, P::beat_tempo_change}' in source
assert "format_menu_bpm(bpm, sizeof(bpm), transport_bpm_x100())" in source

cpp = """
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cassert>
""" + re.search(r"enum class menu_page_t[^}]+};", source)[0]
cpp += "menu_page_t beat_select_parent;"
cpp += function(source, "static menu_page_t menu_parent_page(")
cpp += function(source, "static uint8_t menu_page_depth(")
cpp += function(source, "static void format_menu_bpm(")
for enum in ("pending_beat_source_t", "beat_rec_load_mode_t"):
    cpp += re.search(r"enum class " + enum + r"[^}]+};", source)[0]
cpp += """
enum class kit_edit_state_t { idle, confirm_beat_rec };
kit_edit_state_t kit_edit_state;
pending_beat_source_t pending_beat_source;
bool loop_length_fixed, recorded;
unsigned loop_length_msec, menu_cursor, menu_depth, loads;
unsigned transport_bpm_x100() { return loop_length_fixed ? 12000 : 0; }
bool beat_rec_has_user_events(bool, bool) { return recorded; }
void execute_pending_beat_load(beat_rec_load_mode_t mode) {
  assert(mode == beat_rec_load_mode_t::follow_new_beat);
  ++loads;
}
unsigned menu_dynamic_depth() { return 4; }
void menu_sound_navigate(int) {}
void draw_menu_page_transition(int) {}
void draw_menu_keypad() {}
""" + confirm
cpp += """
int main() {
  using S = pending_beat_source_t;
  S sources[] = {S::builtin_pattern, S::builtin_audio, S::sd_midi, S::sd_audio, S::sampler_pad};
  loop_length_fixed = true;
  loop_length_msec = 4000;
  for (auto source : sources) {
    pending_beat_source = source;
    for (int i = 0; i < 2; ++i) {
      recorded = i != 0;
      kit_edit_state = kit_edit_state_t::idle;
      menu_cursor = 1;
      begin_pending_beat_load();
      assert(kit_edit_state == kit_edit_state_t::confirm_beat_rec && menu_cursor == 0 && !loads);
    }
  }
  loop_length_fixed = recorded = false;
  begin_pending_beat_load();
  assert(loads == 1);
  using P = menu_page_t;
  beat_select_parent = P::music;
  assert(menu_parent_page(P::beat_select) == P::music);
  beat_select_parent = P::loop_bgm;
  assert(menu_parent_page(P::beat_select) == P::loop_bgm);
  assert(menu_parent_page(P::beat_tempo_change) == P::music);
  assert(menu_parent_page(P::grid_swing) == P::music);
  assert(menu_page_depth(P::beat_tempo_change) == 2);
  assert(menu_page_depth(P::beat_tempo_apply) == 3);
  char text[16];
  auto check = [&](unsigned bpm, const char* expected) {
    format_menu_bpm(text, sizeof(text), bpm);
    assert(!strcmp(text, expected));
  };
  check(0, "--"); check(12000, "120"); check(12050, "120.5"); check(12005, "120.05");
}
"""
with tempfile.TemporaryDirectory() as directory:
    binary = directory + "/menu"
    subprocess.run(["c++", "-std=c++17", "-x", "c++", "-", "-o", binary],
                   input=cpp, text=True, check=True)
    subprocess.run([binary], check=True)

save = function(source, "static void save_sampler_groove_resume(")
load = function(source, "static void load_sampler_groove_resume(")
for key in ('"quantize"', '"noteGridIndex"', '"swingAmount"'):
    assert key in save, key
    assert key in load, key

menu_set = function(source, "static void menu_value_set(")
assert menu_set.count("menu_groove_save_pending = true") == 3
service = function(source, "static void service_menu_settings_save(")
assert "save_sampler_groove_resume()" in service
assert "load_sampler_groove_resume()" in source[source.index("const bool resumed = load_resume_kit();"):]

print("PASS: Music Setting, BPM formatting, shared Beat selection and Quantize/Note Grid/Swing reboot persistence")
