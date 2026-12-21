#!/usr/bin/env python3
"""Verify Sample Edit entry behavior and Synth-page Pad assignments."""

import pathlib


ROOT = pathlib.Path(__file__).resolve().parents[1]
APP = (ROOT / "main/sampler/sampler_app.cpp").read_text()
POOL = (ROOT / "main/sampler/sampler_pool.hpp").read_text()


def function(source: str, signature: str) -> str:
    start = source.index(signature)
    brace = source.index("{", start)
    depth = 1
    end = brace + 1
    while depth:
        depth += (source[end] == "{") - (source[end] == "}")
        end += 1
    return source[start:end]


enter_edit = function(APP, "static void enter_edit(int pad)\n{")
handler = function(APP, "static void handle_edit_function_pad(int pad)")
draw = function(APP, "static void draw_pad_content(")

assert "if (loop_playing) { loop_toggle_play(); }" in enter_edit

assert "edit_param = edit_param_volume;" in enter_edit.split("if (old < 0) {", 1)[1].split("}", 1)[0]

for mapping in (
    "case 5: edit_param = 12; break;",
    "case 6: edit_param = 9; break;",
    "case 7: edit_param = 13; break;",
):
    assert mapping in handler

for label in ('label = "Atk";', 'label = "Rel";', 'label = "Tune";', 'label = "Sus";'):
    assert label in draw

assert 'label = "Back";' not in draw
assert "case 8:" not in handler.split("if (edit_synth_page) {", 1)[1].split("if (loop_playing && sample_edit_requires_stopped_loop", 1)[0]
actions = function(APP, "static fn_action_style_t fn_action_style(int fn)")
assert 'edit_chop_page || edit_timing_page || edit_synth_page' in actions
assert '"OK", menu_ok_label_color, menu_ok_bg' in actions
assert '"Back", menu_back_label_color, menu_back_bg' in actions
assert '"Exit", menu_exit_label_color, menu_exit_bg' in actions
assert 'current_mode == sampler_mode_t::mode_fx && fn == 2 && mixer_active' in actions
assert 'draw_mixer_faders(d, cx, cy,' in APP
assert 'd.drawString("MIX", cx, cy)' not in APP
assert 'mixer_set_active(!mixer_active)' in APP
assert "else if ((edit_timing_page || edit_synth_page) && fn == 2)" in APP

assert 'case 3:\n      label = "Time";' in draw
assert 'label = "Point";' in draw
assert 'd.drawString(number == 3 ? "Beat"' in draw
assert 'case 2:\n      label = "Synth";' in draw
assert 'case 8:\n      label = "Choke";' in draw
root_actions = handler.split("if (loop_playing && sample_edit_requires_stopped_loop", 1)[1]
assert "edit_synth_page = true;" in root_actions.split("case 2:", 1)[1].split("case 3:", 1)[0]
assert "slot.choke_enabled = !slot.choke_enabled;" in root_actions.split("case 8:", 1)[1].split("case 9:", 1)[0]
timing_handler = handler.split("if (edit_timing_page)", 1)[1].split("if (chop_edit_control_locked", 1)[0]
assert "mark_edit_beat_anchor_from_preview()" in timing_handler
assert "edit_param = 14;" in timing_handler
assert "number != 7 || slot.isChopSlice()" in timing_handler
assert "slot.beat_sync_enabled = !slot.beat_sync_enabled;" in timing_handler
assert "sync_locked = edit_timing_page && number == 7 && edited.isChopSlice()" in draw
assert '"Beat Point", "BEAT SYNC"' in APP
assert "bool beat_sync_enabled = false;" in POOL
assert "closest(beat_sync_enabled ? bpm : 0, source_bpm_x100)" in POOL
assert 'number == 5 ? "50%" : "200%"' in draw
assert "speed == old_speed ? 100 : speed" in timing_handler
assert "slot.speed_percent = old_speed;" in timing_handler
assert 'object["speedPercent"] = slot.speed_percent;' in APP
assert 'object["speedPercent"] | 100' in APP
assert 'object["beatSyncEnabled"] = slot.beat_sync_enabled;' in APP
assert 'slot.beat_sync_enabled = object["beatSyncEnabled"] | (slot.source_bpm_x100 != 0);' in APP
assert "slot.bindSyncTempo(transport_bpm_x100())" in timing_handler
assert APP.count("setSourceTempo(read_source_tempo(data, size))") == 2
assert "slot.setSourceTempo(source.bpm_x100)" in APP
assert "edit_param_slice_start" in timing_handler and "edit_param_slice_end" in timing_handler
assert "draw_edit_detail_wave(c, slot)" in APP
assert "preview_chop_edit_edge();" in APP
assert 's["assetOffsetFrames"] = chop_asset_offset(slot);' in APP
assert 's["sliceFrames"] = slot.frames;' in APP
assert "load_project_chop_source((uint8_t)pad" in APP

print("PASS: Sample Edit transport, Timing layout, Beat Sync gating and persistence, and Synth controls")
