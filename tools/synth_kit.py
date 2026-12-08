#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""The public drum kit, made by code: eight sounds from sine sweeps, noise and a few ringing tones. No recordings and
nobody else's samples, so the kit may ship in the public package (The Firmware Hub's "sounds: own"). The random numbers
come from a fixed seed: the same files every time.

    tools/synth_kit.py OUTDIR      writes OUTDIR/Kick.wav ... (16-bit, 44.1 kHz, mono)"""
import array
import math
import random
import sys
import wave
from pathlib import Path

RATE = 44100
PEAK = 0.55                         # about -5 dBFS: the instrument's output stays at most half of full scale


def n_of(seconds):
    return int(seconds * RATE)


def noise(rng, n):
    return [rng.uniform(-1.0, 1.0) for _ in range(n)]


def highpass(x, amount=0.9):
    """a one-pole high-pass: what stays is the hiss"""
    out, prev_in, prev_out = [], 0.0, 0.0
    for v in x:
        prev_out = amount * (prev_out + v - prev_in)
        prev_in = v
        out.append(prev_out)
    return out


def lowpass(x, k):
    out, y = [], 0.0
    for v in x:
        y += k * (v - y)
        out.append(y)
    return out


def sweep(f0, f1, seconds, curve):
    """a sine whose pitch falls from f0 to f1 (an exponential curve of the given speed)"""
    out, phase = [], 0.0
    for i in range(n_of(seconds)):
        t = i / RATE
        f = f1 + (f0 - f1) * math.exp(-t * curve)
        phase += 2 * math.pi * f / RATE
        out.append(math.sin(phase))
    return out


def decay(x, seconds):
    """an exponential fall to about a thousandth over `seconds`, and a short fade at the very end"""
    n = len(x)
    out = [v * math.exp(-6.9 * i / (seconds * RATE)) for i, v in enumerate(x)]
    for i in range(min(200, n)):
        out[n - 1 - i] *= i / 200.0
    return out


def mix(*parts):
    n = max(len(p) for p in parts)
    return [sum(p[i] if i < len(p) else 0.0 for p in parts) for i in range(n)]


def gain(x, g):
    return [v * g for v in x]


def finish(x):
    """take the DC out and bring the peak to PEAK"""
    mean = sum(x) / len(x)
    x = [v - mean for v in x]
    peak = max(abs(v) for v in x) or 1.0
    return [int(round(v / peak * PEAK * 32767)) for v in x]


def kick(rng):
    body = decay(sweep(170.0, 48.0, 0.38, 28.0), 0.30)
    click = decay(highpass(noise(rng, n_of(0.01))), 0.006)
    return mix(body, gain(click, 0.35))


def snare(rng):
    tone = decay(sweep(240.0, 175.0, 0.2, 18.0), 0.09)
    hiss = decay(highpass(noise(rng, n_of(0.32)), 0.82), 0.17)
    return mix(gain(tone, 0.8), gain(hiss, 0.9))


def hat(rng, seconds):
    n = n_of(seconds)
    metal = [sum(math.sin(2 * math.pi * f * i / RATE) for f in (3150.0, 4470.0, 5890.0, 7330.0)) for i in range(n)]
    return decay(mix(gain(highpass(noise(rng, n), 0.93), 0.8), gain(metal, 0.12)), seconds * 0.55)


def clap(rng):
    parts = []
    for k in range(4):                                    # a few quick bursts, then a tail
        burst = decay(highpass(lowpass(noise(rng, n_of(0.012)), 0.6), 0.7), 0.008)
        parts.append([0.0] * n_of(0.011 * k) + burst)
    tail = [0.0] * n_of(0.040) + decay(highpass(lowpass(noise(rng, n_of(0.30)), 0.5), 0.8), 0.14)
    return mix(*parts, gain(tail, 0.7))


def tom(rng):
    return mix(decay(sweep(230.0, 115.0, 0.4, 9.0), 0.26), gain(decay(highpass(noise(rng, n_of(0.01))), 0.005), 0.12))


def cymbal(rng):
    n = n_of(0.8)
    metal = [sum(math.sin(2 * math.pi * f * i / RATE) for f in (2870.0, 4210.0, 5360.0, 6810.0, 8420.0, 9650.0)) for i in range(n)]
    return decay(mix(gain(highpass(noise(rng, n), 0.9), 0.7), gain(metal, 0.08)), 0.45)


def rim(rng):
    n = n_of(0.07)
    ring = [math.sin(2 * math.pi * 820.0 * i / RATE) + 0.8 * math.sin(2 * math.pi * 1740.0 * i / RATE) for i in range(n)]
    return mix(decay(ring, 0.03), gain(decay(highpass(noise(rng, n_of(0.004))), 0.003), 0.3))


SOUNDS = [("Kick", kick), ("Snare", snare), ("Hi Hat Closed", lambda r: hat(r, 0.09)), ("Hi Hat Open", lambda r: hat(r, 0.38)),
          ("Clap", clap), ("Tom", tom), ("Cymbal", cymbal), ("Rim", rim)]


def write(outdir):
    outdir = Path(outdir)
    outdir.mkdir(parents=True, exist_ok=True)
    for number, (name, make) in enumerate(SOUNDS):
        rng = random.Random(0x5EED + number)             # each sound has its own stream: changing one leaves the others alone
        data = array.array("h", finish(make(rng)))
        with wave.open(str(outdir / f"{name}.wav"), "wb") as w:
            w.setnchannels(1)
            w.setsampwidth(2)
            w.setframerate(RATE)
            w.writeframes(data.tobytes())


if __name__ == "__main__":
    if len(sys.argv) != 2:
        raise SystemExit(__doc__)
    write(sys.argv[1])
    print(f"synth_kit: {len(SOUNDS)} sounds in {sys.argv[1]}")
