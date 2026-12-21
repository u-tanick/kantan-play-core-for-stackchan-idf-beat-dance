#!/usr/bin/env python3
"""Keep the Sampler's fixed menu surface bilingual."""

import pathlib
import re


ROOT = pathlib.Path(__file__).resolve().parents[1]
SOURCE = (ROOT / "main/sampler/sampler_app.cpp").read_text()
LOCALE = (ROOT / "main/sampler/sampler_menu_locale.hpp").read_text()


def block(start: str, end: str) -> str:
    return SOURCE[SOURCE.index(start):SOURCE.index(end, SOURCE.index(start))]


translations = dict(re.findall(r'\{ "([^"]+)", "([^"]+)" \}', LOCALE))
menu_definitions = block("static const sampler_menu_item_t* menu_root_items_for_current_page", "static void service_surface_sync(")
labels = set(re.findall(r'\{ "([^"]+)",\s+menu_item_kind_t::', menu_definitions))

# Protocol, format and product names intentionally remain language-neutral.
language_neutral = {
    "Wi-Fi", "WPS", "LED", "General MIDI", "USB MIDI Device", "USB MIDI PC",
    "USB Keyboard", "BLE MIDI", "USB Gamepad",
}
missing = sorted(labels - translations.keys() - language_neutral)
assert not missing, f"fixed menu labels missing Japanese text: {missing}"

page_titles = block("static const char* menu_page_title", "static menu_page_t menu_parent_page")
fixed_titles = set(re.findall(r'title = "([^"]+)"', page_titles)) | {"Menu"}
missing_titles = sorted(fixed_titles - translations.keys() - language_neutral)
assert not missing_titles, f"menu page titles missing Japanese text: {missing_titles}"

assert "sampler_menu_text(items[index].label)" in SOURCE
assert 'static constexpr const char* langs[] = { "English", "日本語" };' in SOURCE
assert 'return sampler_menu_text(off_on[index ? 1 : 0]);' in SOURCE
assert 'd.drawString(sampler_menu_text("Back")' in SOURCE

# Navigation labels stay in English even when the prompt is Japanese.
for label in ("OK", "Back", "BACK", "Exit"):
    assert translations.get(label, label) == label
assert 'draw_menu_label(d, ok ? "OK" : "Back",' in SOURCE
nav = block("static void draw_menu_label(", "static void draw_fn_content(")
assert 'icon_t::ok, cx, cy - 8, 8' in nav
assert 'const int y = cy + 9;' in nav
assert 'icon_t::exit_door, cx, cy + 8, 8' in nav
assert 'cx - 8, cy - 2, 16, 4' in nav and 'cx - 2, cy - 8, 4, 16' in nav
assert 'draw_icon(d, icon_t::touch,' in SOURCE and 'd.drawString("TOUCH",' not in SOURCE
assert 'if (ok || back || chop)' in nav and 'const int dir = back ? -1 : 1;' in nav
assert 'fg = btn == 4 ? menu_exit_label_color : menu_back_label_color;' in SOURCE

for english, japanese in {
    "File Editor": "ファイルエディタ",
    "FILE EDITOR": "ファイルエディタ",
    "File Editor Connected": "ファイルエディタ接続済",
    "Scan for File Editor": "ファイルエディタを開く",
    "Beat Setting": "ビート設定",
    "Sampler Setting": "サンプラー設定",
    "Music Setting": "ミュージック設定",
    "Tempo (BPM)": "テンポ (BPM)",
    "Grid / Swing": "グリッド / スウィング",
    "Select Beat": "ビート選択",
    "Key / Scale": "キー / スケール",
    "Music Track": "ミュージックトラック",
    "Set BPM": "BPM設定",
    "Swing": "スウィング",
    "Bass Setting": "ベース設定",
    "Melody Setting": "メロディ設定",
    "Chord Setting": "コード設定",
    "Loop": "演奏ループ",
    "Clear Rec": "録音した演奏を消去",
    "Clear Loop": "ループを空にする",
    "Clear Patterns": "伴奏パターンを消去",
    "Delete Loop Section": "セクションを削除",
    "Learn": "割り当て設定",
}.items():
    assert translations.get(english) == japanese, f"unexpected Japanese label for {english}"

print(f"PASS: {len(labels)} fixed menu labels and {len(fixed_titles)} page titles are bilingual")
