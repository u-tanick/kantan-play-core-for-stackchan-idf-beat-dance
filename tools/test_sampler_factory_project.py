#!/usr/bin/env python3
"""Check factory settings, embedded assets and physical Dance pad order."""

import json
from pathlib import Path
import re
import struct

ROOT = Path(__file__).resolve().parents[1]
APP = (ROOT / "main/sampler/sampler_app.cpp").read_text()
LIBRARY = (ROOT / "main/sampler/sampler_samples.hpp").read_text()
ASSETS = ROOT / "docs/Sample_Sound/KANTAN_01"


def main():
    project = json.loads((ASSETS / "project.json").read_text())
    assert not re.search(r'/sampler/', json.dumps(project))
    assert project["beat"]["drumKit"] == "dance"
    assert project["beat"]["tempoBpmX2"] == 240
    section = project["loop"]["sections"][project["loop"]["activeSection"]]
    assert project["loop"]["lengthMs"] == section["timing"]["lengthMs"] == 4000
    assert project["beat"]["baseLengthMs"] == section["pattern"]["baseLengthMs"] == 4000
    assert section["pattern"]["tempoBpmX2"] == 240
    assert all(0 <= event["pos"] < 4000 for event in section["events"])
    assert project["synth"]["chord"]["source"] == 0
    assert project["synth"]["chord"]["program"] == 62
    pads = project["samples"]
    assert [p["internalPad"] for p in pads] == [0, 1, 4, 5, 6, 7, 8, 9, 10, 11]
    assert {p["name"] for p in pads if p.get("beatSyncEnabled")} == {
        "Rep_Hat", "Fx_05.wav", "Fall_01.wav", "Fall_02.wav"}
    assert [p["name"] for p in pads] == [
        "AIR HORN", "Rep_Hat", "Fx_05.wav", "Fall_01.wav", "Beep_01.wav",
        "Beep_02.wav", "VOICE 1", "VOICE 2", "VOICE 3", "Fall_02.wav"]
    voice1 = next(p for p in pads if p["internalPad"] == 8)  # Physical P1
    assert voice1["file"] == "builtin:VOICE 1" and voice1["beatAnchorEnabled"]
    assert voice1["start"] <= voice1["beatAnchorFrame"] == 1824 < voice1["end"] and not voice1["reverse"]
    drums = sorted(project["beat"]["pads"], key=lambda p: (2 - p["internalPad"] // 4, p["internalPad"] % 4))
    kit = re.search(r'dance_beat_sounds\[def::pad::pad_count\] = \{(.*?)\};', APP, re.S)[1]
    assert re.findall(r'\{ "(.*?)", 256 \}', kit) == [p["name"] for p in drums]
    assert {p["name"] for p in drums if not p["overlap"]} == {"Hat-C_Electro", "Hat-O_Electro"}
    packed = {}
    for asset in ASSETS.glob("*.ima"):
        data = asset.read_bytes()
        assert data[:4] == b"KIMA" and data[8:16] == b"WAVEfmt "
        pcm_bytes, = struct.unpack_from("<I", data, 40)
        assert len(data) == 44 + (pcm_bytes + 3) // 4
        packed[asset.stem] = pcm_bytes // 2
    assert len(packed) == 20
    for name in ("Fx_05", "Beep_01", "Beep_02"):
        assert name in packed and f'"{name}.wav"' in LIBRARY
    packed_symbols = dict(re.findall(r'SAMPLER_IMPORT_WAV\("KANTAN_01/([^"]+)\.ima",\s*(\w+)\);', LIBRARY))
    samples = dict(re.findall(r'\{\s*"([^"]+)",\s*(ima_\w+),', LIBRARY))
    frames = {name: packed[asset] for name, symbol in samples.items()
              for asset, asset_symbol in packed_symbols.items() if asset_symbol == symbol}
    for pad in pads + drums:
        name = pad["name"]
        assert pad["file"] == "builtin:" + name
        assert f'"{name}"' in LIBRARY
        if name not in ("AIR HORN", "VOICE 1", "VOICE 2", "VOICE 3", "VOICE 4"):
            assert 0 <= pad["start"] < pad["end"] <= frames[name]
            if pad in drums:
                assert pad["end"] == frames[name]
    assert not any(f'"{name}"' in LIBRARY for name in ("CAT", "SHEEP", "GUNSHOT"))
    assert "load_factory_document(true)" in APP and "load_factory_document(false)" in APP
    assert '"LOAD? OK AGAIN", 3200, true' in APP
    print("PASS: KANTAN_01 sample kit, Dance pad order and packed factory sounds")


if __name__ == "__main__":
    main()
