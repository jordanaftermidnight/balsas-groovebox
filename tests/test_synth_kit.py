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


def test_eight_lanes_levels_and_lengths():
    with tempfile.TemporaryDirectory() as d:
        synth_kit.write(Path(d))
        for name in LANES:
            a = read(Path(d) / f"{name}.wav")
            peak = max(abs(x) for x in a) / 32768.0
            db = 20 * math.log10(peak)
            assert -12.0 <= db <= -3.0, (name, db)                       # well under half of full scale at the top
            assert 0.04 <= len(a) / 44100 <= 1.2, (name, len(a))
            assert abs(sum(a) / len(a)) < 400, (name, "a DC offset")


def test_deterministic():
    with tempfile.TemporaryDirectory() as d1, tempfile.TemporaryDirectory() as d2:
        synth_kit.write(Path(d1))
        synth_kit.write(Path(d2))
        for name in LANES:
            assert (Path(d1) / f"{name}.wav").read_bytes() == (Path(d2) / f"{name}.wav").read_bytes(), name


def test_sounds_differ_and_are_not_silent_noise_copies():
    with tempfile.TemporaryDirectory() as d:
        synth_kit.write(Path(d))
        blobs = {name: (Path(d) / f"{name}.wav").read_bytes() for name in LANES}
        assert len(set(blobs.values())) == 8
        kick = read(Path(d) / "Kick.wav")
        assert sum(abs(x) for x in kick[:2000]) > 20 * sum(abs(x) for x in kick[-2000:]), "the kick decays"


def test_the_kit_builds_and_is_small():
    cfg = ROOT / "tools" / "kits.public.json"
    data = json.loads(cfg.read_text())
    assert len(data["kits"]) == 1 and data["kits"][0]["name"] == "BALSAS" and data["kits"][0]["lanes"] == LANES
    with tempfile.TemporaryDirectory() as d:
        synth_kit.write(Path(d) / data["kits"][0]["dir"])
        blob = make_kits.build(cfg, d)
    assert 8 < len(blob) <= 80 * 1024, len(blob)
    magic = struct.unpack_from("<I", blob, 0)[0]
    assert magic != 0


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
