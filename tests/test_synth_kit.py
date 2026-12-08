#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""The public drum kit: eight sounds made by code (tools/synth_kit.py), no recordings, no one else's samples."""
import array
import json
import math
import struct
import sys
import tempfile
import wave
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import make_kits  # noqa: E402
import synth_kit  # noqa: E402

LANES = ["Kick", "Snare", "Hi Hat Closed", "Hi Hat Open", "Clap", "Tom", "Cymbal", "Rim"]


def read(path):
    with wave.open(str(path)) as w:
        assert w.getframerate() == 44100 and w.getsampwidth() == 2 and w.getnchannels() == 1, path
        return array.array("h", w.readframes(w.getnframes()))


def test_every_kit_has_eight_lanes_levels_and_lengths():
    with tempfile.TemporaryDirectory() as d:
        synth_kit.write_all(Path(d))
        for _, folder, _ in synth_kit.KITS:
            for name in LANES:
                a = read(Path(d) / folder / f"{name}.wav")
                peak = max(abs(x) for x in a) / 32768.0
                db = 20 * math.log10(peak)
                assert -12.0 <= db <= -3.0, (folder, name, db)                # well under half of full scale at the top
                assert 0.03 <= len(a) / 44100 <= 1.2, (folder, name, len(a))
                assert abs(sum(a) / len(a)) < 600, (folder, name, "a DC offset")


def test_deterministic():
    with tempfile.TemporaryDirectory() as d1, tempfile.TemporaryDirectory() as d2:
        synth_kit.write_all(Path(d1))
        synth_kit.write_all(Path(d2))
        for _, folder, _ in synth_kit.KITS:
            for name in LANES:
                assert (Path(d1) / folder / f"{name}.wav").read_bytes() == (Path(d2) / folder / f"{name}.wav").read_bytes(), (folder, name)


def test_sounds_differ_within_and_between_kits_and_the_kick_decays():
    with tempfile.TemporaryDirectory() as d:
        synth_kit.write_all(Path(d))
        blobs = {}
        for _, folder, _ in synth_kit.KITS:
            for name in LANES:
                blobs[(folder, name)] = (Path(d) / folder / f"{name}.wav").read_bytes()
        assert len(set(blobs.values())) == 8 * len(synth_kit.KITS)
        for _, folder, _ in synth_kit.KITS:
            kick = read(Path(d) / folder / "Kick.wav")
            assert sum(abs(x) for x in kick[:2000]) > 8 * sum(abs(x) for x in kick[-2000:]), (folder, "the kick decays")


def test_the_kits_build_and_are_small():
    cfg = ROOT / "tools" / "kits.public.json"
    data = json.loads(cfg.read_text())
    assert [k["name"] for k in data["kits"]] == [k[0] for k in synth_kit.KITS]
    assert all(k["lanes"] == LANES and len(k["name"]) <= 11 for k in data["kits"])
    with tempfile.TemporaryDirectory() as d:
        synth_kit.write_all(Path(d))
        blob = make_kits.build(cfg, d)
        for one in data["kits"]:                                         # each kit alone: about 40 KB
            single = Path(d) / "one.json"
            single.write_text(json.dumps({"kits": [one]}))
            assert 8 < len(make_kits.build(single, d)) <= 56 * 1024, (one["name"], len(make_kits.build(single, d)))
    assert 8 < len(blob) <= 200 * 1024, len(blob)                        # room: the program leaves 100 KB spare before them
    assert struct.unpack_from("<I", blob, 4)[0] == len(data["kits"])


def test_kit_names_carry_no_one_elses_trademark():
    names = " ".join(k[0] for k in synth_kit.KITS).upper()
    for bad in ("909", "808", "C64", "SID", "COMMODORE", "GAME BOY", "GAMEBOY", "ROLAND", "NINTENDO", "TR-"):
        assert bad not in names, bad


def test_no_audio_file_is_tracked():
    import subprocess
    out = subprocess.run(["git", "-C", str(ROOT), "ls-files"], capture_output=True, text=True).stdout.split("\n")
    bad = [f for f in out if f.lower().endswith((".wav", ".aif", ".aiff", ".flac", ".mp3", ".ogg", ".sf2", ".syx")) or f.startswith("samples/")]
    assert not bad, bad


if __name__ == "__main__":
    for name, fn in list(globals().items()):
        if name.startswith("test_"):
            fn()
    print("synth kit: ok")
