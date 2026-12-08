#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""tools/make_kits.py against the C decoder (build/kitdec)."""
import array
import json
import math
import struct
import subprocess
import sys
import tempfile
import wave
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
TOOL = ROOT / "tools" / "make_kits.py"


def wav(path, samples, channels=1):
    with wave.open(str(path), "wb") as w:
        w.setnchannels(channels)
        w.setsampwidth(2)
        w.setframerate(44100)
        data = array.array("h")
        for s in samples:
            data.extend([s] * channels)
        w.writeframes(data.tobytes())


def build(config, samples, out):
    return subprocess.run([sys.executable, str(TOOL), "--config", str(config), "--samples", str(samples), "--out", str(out)],
                          capture_output=True, text=True)


def lane(kits, k, n):
    r = subprocess.run([str(ROOT / "build" / "kitdec"), str(kits), str(k), str(n)], capture_output=True)
    assert r.returncode == 0, r.returncode
    return array.array("h", r.stdout)


def main():
    with tempfile.TemporaryDirectory() as t:
        t = Path(t)
        (t / "s" / "k1").mkdir(parents=True)
        sine = [int(20000 * math.sin(2 * math.pi * 440 * i / 44100)) for i in range(4410)]
        names = [f"n{i}" for i in range(8)]
        for i, n in enumerate(names):
            wav(t / "s" / "k1" / f"{n}.wav", sine + [0] * 2000, channels=2 if i == 1 else 1)
        cfg = t / "kits.json"
        cfg.write_text(json.dumps({"kits": [{"name": "ONE", "dir": "k1", "lanes": names, "choke": [0, 0, 1, 1, 0, 0, 0, 0]},
                                            {"name": "TWO", "dir": "k1", "lanes": names, "choke": [0] * 8}]}))
        r = build(cfg, t / "s", t / "kits.bin")
        assert r.returncode == 0, r.stderr
        data = (t / "kits.bin").read_bytes()
        assert data[:4] == b"GBKS" and struct.unpack_from("<I", data, 4)[0] == 2 and len(data) % 4 == 0
        for k, n in ((0, 0), (0, 1), (1, 7)):
            got = lane(t / "kits.bin", k, n)
            assert 4400 <= len(got) <= 4412, len(got)             # the silent tail is gone
            err = sum((a - b) ** 2 for a, b in zip(sine[:4000], got[:4000]))
            sig = sum(a * a for a in sine[:4000])
            assert 10 * math.log10(sig / max(err, 1)) > 20
            assert abs(got[-1]) < 2000                            # faded where it was cut
        print("ok sine round trip")
        r = build(cfg, t / "nothing", t / "none.bin")
        assert r.returncode == 0 and (t / "none.bin").read_bytes() == b"GBKS" + bytes(4), r.stderr
        print("ok no samples, no kits")
    if (ROOT / "samples" / "er1").is_dir() and (ROOT / "tools" / "kits.json").is_file():
        with tempfile.TemporaryDirectory() as t:
            r = build(ROOT / "tools" / "kits.json", ROOT / "samples", Path(t) / "k.bin")
            assert r.returncode == 0, r.stderr
            data = (Path(t) / "k.bin").read_bytes()
            assert struct.unpack_from("<I", data, 4)[0] == 3 and len(data) < 250_000, len(data)
            print(f"ok the owner's three kits: {len(data)} bytes")


if __name__ == "__main__":
    main()
