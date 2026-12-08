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


def finish_hp(x):
    """like finish, but the DC goes out through a 25 Hz high-pass: a pulse wave's offset ends with the sound, and the silent
    tail stays silent (a subtracted mean would leave it a constant)"""
    x = highpass(x, 0.9965)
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


# ---- shared helpers for the other kits -------------------------------------------------------------------------------
def square(f, n, duty=0.5, f_end=None):
    """a pulse wave of `n` samples, +-1; f_end makes the pitch fall (or rise) in a straight line"""
    out, phase = [], 0.0
    for i in range(n):
        fi = f if f_end is None else f + (f_end - f) * i / max(1, n - 1)
        phase = (phase + fi / RATE) % 1.0
        out.append(1.0 if phase < duty else -1.0)
    return out


def triangle(f, n, f_end=None):
    out, phase = [], 0.0
    for i in range(n):
        fi = f if f_end is None else f + (f_end - f) * i / max(1, n - 1)
        phase = (phase + fi / RATE) % 1.0
        out.append(4.0 * abs(phase - 0.5) - 1.0)
    return out


def lfsr(rng, clock, seconds, short=False):
    """the noise of a shift-register chip: a 15-bit (or 7-bit, a buzzier tone) register stepped at `clock` Hz and held"""
    n, bits = n_of(seconds), 7 if short else 15
    reg = (rng.getrandbits(bits) or 1)
    step, acc, cur, out = clock / RATE, 0.0, 1.0, []
    for _ in range(n):
        acc += step
        while acc >= 1.0:
            acc -= 1.0
            bit = (reg ^ (reg >> 1)) & 1
            reg = (reg >> 1) | (bit << (bits - 1))
        cur = 1.0 if reg & 1 else -1.0
        out.append(cur)
    return out


def crush(x, bits, hold):
    """fewer levels and a lower sample rate: the grain of an old chip"""
    levels = float(2 ** (bits - 1))
    out, last = [], 0.0
    for i, v in enumerate(x):
        if i % hold == 0:
            last = round(max(-1.0, min(1.0, v)) * levels) / levels
        out.append(last)
    return out


def steps_env(x, seconds, steps):
    """a volume that falls in `steps` equal stages to nothing (the envelope of a chip with a 4-bit volume)"""
    n = len(x)
    stage = max(1, int(seconds * RATE / steps))
    return [v * max(0.0, 1.0 - (i // stage) / max(1, steps - 1)) for i, v in enumerate(x[: n])]


def drive(x, amount):
    return [math.tanh(v * amount) for v in x]


def bandpass(x, lo_k, hi_k):
    return highpass(lowpass(x, lo_k), hi_k)


def metal(freqs, n, wave_fn=None):
    """a handful of square waves at unrelated pitches: a ringing, metallic hiss"""
    out = [0.0] * n
    for f in freqs:
        sq = square(f, n)
        for i in range(n):
            out[i] += sq[i]
    return out


# ---- CLUB: a kit in the manner of a classic analogue drum machine of the late 1980s (made by code) ----------------
def club_kick(rng):
    body = drive(decay(sweep(210.0, 52.0, 0.5, 20.0), 0.42), 1.8)
    click = decay(highpass(noise(rng, n_of(0.008))), 0.004)
    return mix(body, gain(click, 0.25))


def club_snare(rng):
    tone = mix(decay(sweep(330.0, 190.0, 0.18, 22.0), 0.07), gain(decay(sweep(190.0, 150.0, 0.2, 14.0), 0.1), 0.8))
    hiss = decay(highpass(noise(rng, n_of(0.30)), 0.78), 0.16)
    return mix(gain(tone, 0.8), gain(hiss, 0.95))


def club_hat(rng, seconds):
    n = n_of(seconds)
    ring = metal((205.0 * 2.0, 205.0 * 3.0, 205.0 * 4.16, 205.0 * 5.43, 205.0 * 6.79, 205.0 * 8.21), n)
    return decay(highpass(mix(gain(ring, 0.18), gain(noise(rng, n), 0.15)), 0.88), seconds * 0.5)


def club_clap(rng):
    parts = []
    for k in range(3):
        burst = decay(bandpass(noise(rng, n_of(0.014)), 0.5, 0.85), 0.009)
        parts.append([0.0] * n_of(0.016 * k) + burst)
    tail = [0.0] * n_of(0.05) + decay(bandpass(noise(rng, n_of(0.26)), 0.45, 0.88), 0.12)
    return mix(*parts, gain(tail, 0.8))


def club_tom(rng):
    return mix(decay(sweep(185.0, 98.0, 0.32, 12.0), 0.22), gain(decay(highpass(noise(rng, n_of(0.008))), 0.004), 0.12))


def club_cymbal(rng):
    n = n_of(0.9)
    ring = metal((205.0 * 2.0, 205.0 * 3.0, 205.0 * 4.16, 205.0 * 5.43, 205.0 * 6.79, 205.0 * 8.21), n)
    return decay(mix(gain(highpass(noise(rng, n), 0.9), 0.5), gain(ring, 0.1)), 0.5)


def club_rim(rng):
    n = n_of(0.05)
    ring = mix([math.sin(2 * math.pi * 480.0 * i / RATE) for i in range(n)], [0.6 * math.sin(2 * math.pi * 1650.0 * i / RATE) for i in range(n)])
    return mix(decay(ring, 0.022), gain(decay(highpass(noise(rng, n_of(0.003))), 0.002), 0.3))


CLUB = [("Kick", club_kick), ("Snare", club_snare), ("Hi Hat Closed", lambda r: club_hat(r, 0.07)),
        ("Hi Hat Open", lambda r: club_hat(r, 0.32)), ("Clap", club_clap), ("Tom", club_tom), ("Cymbal", club_cymbal),
        ("Rim", club_rim)]


# ---- 8BIT: a kit in the manner of a home computer's sound chip: pulse and triangle voices, noise, coarse and gritty --
def bit_kick(rng):
    x = triangle(330.0, n_of(0.2), 42.0)
    return crush(decay(x, 0.16), 5, 2)


def bit_snare(rng):
    tone = square(260.0, n_of(0.12), 0.25, 150.0)
    hiss = lfsr(rng, 9000.0, 0.22)
    return crush(mix(gain(decay(tone, 0.07), 0.7), gain(decay(hiss, 0.1), 0.9)), 5, 2)


def bit_hat(rng, seconds):
    return crush(decay(lfsr(rng, 26000.0, seconds), seconds * 0.45), 4, 1)


def bit_clap(rng):
    parts = []
    for k in range(3):
        parts.append([0.0] * n_of(0.02 * k) + decay(lfsr(rng, 14000.0, 0.025), 0.012))
    tail = [0.0] * n_of(0.06) + decay(lfsr(rng, 11000.0, 0.2), 0.09)
    return crush(mix(*parts, gain(tail, 0.7)), 5, 2)


def bit_tom(rng):
    return crush(decay(square(300.0, n_of(0.3), 0.25, 105.0), 0.18), 5, 2)


def bit_cymbal(rng):
    return crush(decay(lfsr(rng, 21000.0, 0.55), 0.3), 4, 1)


def bit_rim(rng):
    return crush(decay(square(1250.0, n_of(0.06), 0.125, 900.0), 0.03), 5, 1)


BIT = [("Kick", bit_kick), ("Snare", bit_snare), ("Hi Hat Closed", lambda r: bit_hat(r, 0.05)),
       ("Hi Hat Open", lambda r: bit_hat(r, 0.22)), ("Clap", bit_clap), ("Tom", bit_tom), ("Cymbal", bit_cymbal),
       ("Rim", bit_rim)]


# ---- PIXEL: a kit in the manner of a pocket game console: four voices, 4-bit volume that falls in steps, pitch that
# ---- moves in jumps, a 15-bit and a 7-bit noise register ------------------------------------------------------------
def pix_pitch_steps(f0, f1, seconds, steps, shape):
    """a voice whose pitch moves in `steps` jumps from f0 to f1; shape: 'pulse50', 'pulse125', 'wave'"""
    n, out = n_of(seconds), []
    stage = max(1, n // steps)
    phase = 0.0
    table = [round(7.5 + 7.5 * math.sin(2 * math.pi * k / 32)) / 7.5 - 1.0 for k in range(32)]
    for i in range(n):
        f = f0 + (f1 - f0) * min(steps - 1, i // stage) / max(1, steps - 1)
        phase = (phase + f / RATE) % 1.0
        if shape == "wave":
            out.append(table[int(phase * 32) % 32])
        else:
            out.append(1.0 if phase < (0.125 if shape == "pulse125" else 0.5) else -1.0)
    return out


def pix_kick(rng):
    return crush(steps_env(pix_pitch_steps(170.0, 48.0, 0.2, 8, "wave"), 0.2, 12), 4, 1)


def pix_snare(rng):
    return crush(steps_env(lfsr(rng, 38000.0, 0.2), 0.2, 12), 4, 1)


def pix_hat(rng, seconds):
    return crush(steps_env(lfsr(rng, 90000.0, seconds, short=True), seconds, 8), 4, 1)


def pix_clap(rng):
    parts = []
    for k in range(3):
        parts.append([0.0] * n_of(0.022 * k) + steps_env(lfsr(rng, 52000.0, 0.03), 0.03, 4))
    tail = [0.0] * n_of(0.07) + steps_env(lfsr(rng, 44000.0, 0.18), 0.18, 8)
    return crush(mix(*parts, gain(tail, 0.8)), 4, 1)


def pix_tom(rng):
    return crush(steps_env(pix_pitch_steps(190.0, 105.0, 0.26, 6, "pulse50"), 0.26, 10), 4, 1)


def pix_cymbal(rng):
    return crush(steps_env(lfsr(rng, 110000.0, 0.5, short=True), 0.5, 14), 4, 1)


def pix_rim(rng):
    return crush(steps_env(pix_pitch_steps(1500.0, 1500.0, 0.05, 1, "pulse125"), 0.05, 4), 4, 1)


PIXEL = [("Kick", pix_kick), ("Snare", pix_snare), ("Hi Hat Closed", lambda r: pix_hat(r, 0.04)),
         ("Hi Hat Open", lambda r: pix_hat(r, 0.2)), ("Clap", pix_clap), ("Tom", pix_tom), ("Cymbal", pix_cymbal),
         ("Rim", pix_rim)]

# (name on the screen, folder, sounds): the order is the order in the instrument
KITS = [("BALSAS", "balsas", SOUNDS), ("CLUB", "club", CLUB), ("8BIT", "8bit", BIT), ("PIXEL", "pixel", PIXEL)]


def write(outdir, sounds=None, seed_base=0x5EED, fin=None):
    outdir = Path(outdir)
    outdir.mkdir(parents=True, exist_ok=True)
    for number, (name, make) in enumerate(sounds or SOUNDS):
        rng = random.Random(seed_base + number)         # each sound has its own stream: changing one leaves the others alone
        data = array.array("h", (fin or finish)(make(rng)))
        with wave.open(str(outdir / f"{name}.wav"), "wb") as w:
            w.setnchannels(1)
            w.setsampwidth(2)
            w.setframerate(RATE)
            w.writeframes(data.tobytes())


def write_all(root):
    """every kit of the public package: root/<folder>/<lane>.wav"""
    for index, (_, folder, sounds) in enumerate(KITS):
        write(Path(root) / folder, sounds, 0x5EED + 1000 * index, None if index == 0 else finish_hp)


if __name__ == "__main__":
    if len(sys.argv) != 2:
        raise SystemExit(__doc__)
    write_all(sys.argv[1])
    print(f"synth_kit: {len(KITS)} kits in {sys.argv[1]}")
