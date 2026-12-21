#!/usr/bin/env python3
"""Static acceptance checks for the built-in Sampler Beat presets."""

from pathlib import Path
import re


ROOT = Path(__file__).resolve().parents[1]
SOURCE = (ROOT / "main/sampler/sampler_app.cpp").read_text()
WEB = (ROOT / "docs/sampler-ui/app.js").read_text()
INDEX = (ROOT / "docs/sampler-ui/index.html").read_text()
WIFI = (ROOT / "main/task_wifi.cpp").read_text()


def block(pattern: str, text: str = SOURCE) -> str:
    match = re.search(pattern, text, re.S)
    assert match, f"missing source block: {pattern}"
    return match.group(1)


def hits(name: str) -> list[tuple[int, int, int]]:
    body = block(
        rf"static constexpr beat_pattern_hit_t builtin_{name}\[\]\s*=\s*\{{(.*?)\n\}};"
    )
    return [tuple(map(int, values)) for values in re.findall(
        r"\{\s*(\d+)\s*,\s*(\d+)\s*,\s*(\d+)\s*\}", body
    )]


def quoted_sources(array_name: str) -> list[list[str]]:
    bodies = re.findall(
        rf"static constexpr beat_sound_t {array_name}\[def::pad::pad_count\]\s*=\s*\{{(.*?)\n\}};",
        SOURCE,
        re.S,
    )
    assert bodies, f"missing Kit array: {array_name}"
    return [re.findall(r'\{\s*"([^"]+)"', body) for body in bodies]


metadata = block(
    r"static constexpr builtin_beat_pattern_t builtin_beat_patterns\[\]\s*=\s*\{(.*?)\n\};"
)
presets = re.findall(r'\{\s*"([^"]+)"\s*,\s*"[^"]+"\s*,\s*(\d+)\s*\}', metadata)
expected = [
    ("FOUR ON FLOOR", "120"),
    ("DISCO", "116"),
    ("POP", "100"),
    ("ROCK", "120"),
    ("HOUSE", "124"),
    ("HIP HOP", "88"),
    ("BREAK", "110"),
    ("FUNK", "104"),
    ("REGGAE", "82"),
]
assert presets == expected, f"unexpected preset order or tempo: {presets}"

for token, _bpm in presets:
    slug = token.lower().replace(" ", "")
    base = hits(f"pattern_{slug}")
    if token == "FOUR ON FLOOR":
        assert [(pad, tick) for pad, tick, _ in base] == [(0, 0), (0, 16), (0, 32), (0, 48)]
        continue
    fill = hits(f"fill_{slug}")
    assert base, f"{token}: empty pattern"
    assert any(order == 0 for order, _tick, _velocity in base), f"{token}: no Kick"
    assert any(order == 1 for order, _tick, _velocity in base), f"{token}: no Snare"
    assert any(order in (7, 8, 10, 11) for order, _tick, _velocity in base), (
        f"{token}: no hat, shaker, or cymbal pulse"
    )
    assert len(base) * 2 + len(fill) <= 128, f"{token}: too many two-bar events"
    for section, values in (("base", base), ("fill", fill)):
        assert len({(order, tick) for order, tick, _velocity in values}) == len(values), (
            f"{token}: duplicate {section} hit"
        )
        for order, tick, velocity in values:
            assert 0 <= order < 12, f"{token}: Pad order out of range"
            assert 0 <= tick < 64, f"{token}: tick out of range"
            assert 1 <= velocity <= 127, f"{token}: velocity out of range"
    assert not ({(o, t) for o, t, _v in base} & {(o, t) for o, t, _v in fill}), (
        f"{token}: second-bar fill duplicates its base groove"
    )

midi_body = block(
    r"static constexpr uint8_t beat_midi_note_map\[def::pad::pad_count\]\s*=\s*\{(.*?)\n\};"
)
midi_notes = [int(value) for value in re.findall(r"\b\d+\b", re.sub(r"//.*", "", midi_body))]
assert midi_notes == [36, 40, 37, 39, 41, 43, 45, 42, 70, 49, 51, 46]

assert "load_builtin_beat_sound(pad, sounds[order])" in SOURCE

samples = (ROOT / "main/sampler/sampler_samples.hpp").read_text()
embedded = {}
for path, symbol in re.findall(r'SAMPLER_IMPORT_WAV\("([^"]+)",\s*(\w+)\);', samples):
    assert (ROOT / "docs/Sample_Sound" / path).is_file(), path
    embedded.setdefault(symbol, []).append(Path(path).stem)
drum_ids = dict(re.findall(r'\{\s*"([^"]+)",\s*(\w+),\s*sizeof_\w+', samples))
roles = ("Kick_", "Snare_", "Side_Stick_", "Clap_", "Tom_", "Tom_", "Tom_",
         "HiHat_Closed_", "Shaker_", "Crash_", "Ride_", "HiHat_Open_")
for kit in ("acoustic", "chiptune"):
    for source, role in zip(quoted_sources(f"{kit}_beat_sounds")[-1], roles):
        assert all(stem.startswith(role) for stem in embedded[drum_ids[source]]), (kit, source, role)

for array_name in ("acoustic_beat_sounds", "chiptune_beat_sounds"):
    for sources in quoted_sources(array_name):
        assert len(sources) == 12, f"{array_name}: expected 12 sounds"
        roles = [name.upper() for name in sources[-4:]]
        assert "SHAKER" in roles[0]
        assert "CRASH" in roles[1]
        assert "RIDE" in roles[2]
        assert "HAT" in roles[3]
        assert not any("COWBELL" in source for source in roles)

assert quoted_sources("chiptune_beat_sounds")[-1][10] == quoted_sources("dance_beat_sounds")[0][10] == "Ride_Electro"
assert quoted_sources("acoustic_beat_sounds")[-1][9:11] == ["Crash_Ac", "Ride_Ac"]
assert quoted_sources("chiptune_beat_sounds")[-1][9] == "Crash_CHIP"

assert "static uint8_t pending_beat_pattern = beat_preset_disco;" in SOURCE
assert "return beat_preset_disco;" in SOURCE
assert SOURCE.count("load_builtin_beat_pattern(beat_preset_disco)") >= 1
assert "beat_preset_disco," in SOURCE

catalog = block(r"static constexpr beat_catalog_entry_t beat_catalog\[\] = \{(.*?)\n\};")
slots = re.findall(r'\{ "([^"]+)"(?:, (\w+))? \}', catalog)
assert len(slots) == len(set(name for name, _ in slots)) == 32
assert slots[-1] == ("POP", "beat_preset_pop")
assert sum(source.startswith("smf_") for _, source in slots[:-1]) == 23
assert sum(source.startswith("beat_preset_") for _, source in slots[:-1]) == 8
preview = block(r"builtinBeatPatterns:\[(.*?)\n      \]", WEB)
assert re.findall(r"name:'([^']+)'", preview) == [name for name, source in slots if source]
for token, _bpm in presets:
    assert f"pattern:{token}" in WEB, f"Web preview is missing {token}"
assert "name:'DISCO PATTERN'" in WEB
# The deployed files can change independently of the device's shell.
for asset in ("app.css", "app.js"):
    assert f"{asset}?v=" in INDEX
    assert f"{asset}?v=" in WIFI

midi_load = SOURCE.split("static bool load_midi_beat_file(", 2)[2].split(
    "static bool play_menu_pattern_preview(", 1)[0]
assert "load_builtin_beat_sounds(" not in midi_load
assert "beat_pool_t::" not in midi_load
assert "beat_pad_overlap" not in midi_load
assert "play_menu_pattern_preview(pending_beat_path, midi_beat_start_notes[menu_cursor])" in SOURCE
assert "if (!builtin_pattern && !has_sample) { continue; }" in SOURCE

print("PASS: 31 Beat presets plus legacy POP, fixed Crash/Ride roles, legacy migration, and DISCO defaults")
print("PASS: MIDI Beat import retains pad assignments and MIDI preview skips empty pads")

preview = SOURCE.split("static bool play_menu_pattern_preview(", 2)[2].split("static void clear_active_beat(", 1)[0]
assert "midi_bass_preview.notes = std::move(pattern.bass_notes)" in preview
assert "pattern.melody_notes" not in preview and "pattern.chord_notes" not in preview
assert "!rendered && pattern.bass_notes.empty()" in preview
assert "Preview plays drums and bass only." in WEB
print("PASS: Beat preview schedules only drums and bass")
