#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Turn WAV files into the kit format of engine/kit.h.  make_kits.py [--config tools/kits.json] [--samples samples]
[--out build/kits.bin]. A kit with a missing file is left out; with no samples at all the list is empty."""
import argparse
import array
import json
import struct
import sys
import wave
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
STEP = [7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97, 107,
        118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796, 876,
        963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358,
        5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086,
        29794, 32767]
MOVE = [-1, -1, -1, -1, 2, 4, 6, 8]
SILENCE = 33                      # -60 dB
FADE = 220                        # 5 ms
LANES = 8
HEAD = struct.Struct("<II12s" + "IIB3x" * LANES + "I")


def encode(samples):
    """4-bit IMA, low nibble first, predictor and index starting at 0 (engine/adpcm.h)"""
    pred = idx = 0
    out = bytearray((len(samples) + 1) // 2)
    for n, s in enumerate(samples):
        step = STEP[idx]
        diff = s - pred
        code = 8 if diff < 0 else 0
        diff = abs(diff)
        delta = step >> 3
        for bit, part in ((4, step), (2, step >> 1), (1, step >> 2)):
            if diff >= part:
                code |= bit
                diff -= part
                delta += part
        pred = max(-32768, min(32767, pred - delta if code & 8 else pred + delta))
        idx = max(0, min(88, idx + MOVE[code & 7]))
        out[n >> 1] |= code << (4 * (n & 1))
    return bytes(out)


def load(path):
    """mono 16-bit at 44.1 kHz, the silent tail cut off with a short fade"""
    with wave.open(str(path)) as w:
        if w.getframerate() != 44100 or w.getsampwidth() != 2 or w.getnchannels() not in (1, 2):
            raise SystemExit(f"make_kits: {path}: needs 16-bit 44.1 kHz, mono or stereo")
        a = array.array("h", w.readframes(w.getnframes()))
        if w.getnchannels() == 2:
            a = array.array("h", ((a[i] + a[i + 1]) // 2 for i in range(0, len(a) - 1, 2)))
    end = len(a)
    while end and abs(a[end - 1]) < SILENCE:
        end -= 1
    a = a[:end]
    for i in range(min(FADE, len(a))):
        a[len(a) - 1 - i] = a[len(a) - 1 - i] * i // FADE
    return a


def kit_blob(name, files, choke):
    data = bytearray()
    lanes = []
    for f, c in zip(files, choke):
        x = load(f)
        while len(data) % 4:
            data.append(0)
        lanes += [HEAD.size + len(data), len(x), c]
        data += encode(x)
    total = HEAD.size + len(data)
    head = bytearray(HEAD.pack(0x314B4247, total, name.encode()[:11], *lanes, 0))
    crc = zlib.crc32(bytes(head[:-4]) + bytes(data))
    struct.pack_into("<I", head, HEAD.size - 4, crc)
    return bytes(head) + bytes(data)


def find(directory, stem):
    if directory.is_dir():
        for p in sorted(directory.iterdir()):
            if p.suffix.lower() == ".wav" and p.stem.lower() == stem.lower():
                return p
    return None


def build(config, samples):
    kits = []
    for k in json.loads(Path(config).read_text())["kits"]:
        files = [find(Path(samples) / k["dir"], s) for s in k["lanes"]]
        if len(files) != LANES or None in files:
            print(f"make_kits: {k['name']} left out: not all of its samples are in {samples}/{k['dir']}")
            continue
        kits.append(kit_blob(k["name"], files, k["choke"]))
        print(f"make_kits: {k['name']}: {len(kits[-1]) / 1024:.0f} KB")
    out = bytearray(b"GBKS" + struct.pack("<I", len(kits)))
    for blob in kits:
        out += blob + bytes(-len(blob) % 4)
    return bytes(out)


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--config", default=ROOT / "tools" / "kits.json")
    ap.add_argument("--samples", default=ROOT / "samples")
    ap.add_argument("--out", default=ROOT / "build" / "kits.bin")
    a = ap.parse_args()
    out = Path(a.out)
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_bytes(build(a.config, a.samples))


if __name__ == "__main__":
    sys.exit(main())
