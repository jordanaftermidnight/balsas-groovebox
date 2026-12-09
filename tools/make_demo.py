#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Build the demo video and the audio from the host demo (tests/harness/demo.c):

    python3 tools/make_demo.py            # builds the public kit and the demo, runs it, writes build/demo_media/*

The sound is the firmware's own engine playing its own wiring (nothing recorded, no one else's sounds); the pictures are the
screen as the view code draws it, a drawing of the panel with the controls in use lit, and captions. Needs Pillow (the
venv has it), ffmpeg, a C compiler and the Balsas submodule."""
import array
import json
import math
import subprocess
import sys
import wave
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import panel_layout  # noqa: E402

BUILD = ROOT / "build"
OUT = BUILD / "demo_media"
HALF_MS = 128 * 1000.0 / 44100
FRAME_S = 23 * 128 / 44100          # a frame every 23 half buffers
W, H = 1280, 720


def run(cmd, **kw):
    subprocess.run(cmd, check=True, **kw)


def build_demo(mode=""):
    """the host demo: the public kit, the real firmware wiring, real engine"""
    bal = ROOT / "balsas" / "core" / "src"
    BUILD.mkdir(exist_ok=True)
    run([sys.executable, str(ROOT / "tools" / "build.py"), "--public"], cwd=ROOT, stdout=subprocess.DEVNULL)
    kits = BUILD / "kits_public.bin"
    kits.write_bytes((BUILD / "kits.bin").read_bytes())
    for u in ("gb", "parts", "drums", "fx"):
        run(["c++", "-std=c++17", "-O1", "-DGB_TEST", "-Iengine", "-Ibuild", f"-I{bal}", "-c", f"engine/{u}.cpp", "-o", f"build/harness_{u}.o"], cwd=ROOT)
    run(["cc", "-std=gnu99", "-O1", "-w", "-DFM1_HARNESS", '-DFELUCCA_ID="FM-1_70090"', "-Itests/harness/bsp", "-Ifirmware", "-Iengine", "-Ibuild",
         "-c", "tests/harness/demo.c", "-o", "build/demo_app.o"], cwd=ROOT)
    objs = [f"build/harness_{u}.o" for u in ("gb", "parts", "drums", "fx")] + [str(p.relative_to(ROOT)) for p in BUILD.glob("host_*.o")]
    run(["c++", "-o", "build/demo", "build/demo_app.o", *objs], cwd=ROOT)
    if (BUILD / "demo_out").exists():
        run(["rm", "-rf", str(BUILD / "demo_out")])
    run([str(BUILD / "demo"), str(BUILD / "demo_out"), str(kits)] + ([mode] if mode else []), cwd=ROOT)


def font(size):
    for p in ("/System/Library/Fonts/Menlo.ttc", "/usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf"):
        if Path(p).exists():
            return ImageFont.truetype(p, size)
    return ImageFont.load_default()


def captions():
    rows = []
    for line in (BUILD / "demo_out" / "captions.tsv").read_text().splitlines():
        t, lights, text = line.split("\t", 2)
        rows.append((float(t), lights, text))
    return rows


def normalise(src, dst, peak_db=-1.5):
    """the demo's loudness: the firmware keeps its output under half of full scale, the listener's volume is not ours"""
    with wave.open(str(src)) as w:
        a = array.array("h", w.readframes(w.getnframes()))
    top = max(abs(x) for x in a) or 1
    g = (10 ** (peak_db / 20) * 32767) / top
    b = array.array("h", (max(-32768, min(32767, int(x * g))) for x in a))
    with wave.open(str(dst), "wb") as w:
        w.setnchannels(2)
        w.setsampwidth(2)
        w.setframerate(44100)
        w.writeframes(b.tobytes())
    return g


def compose(mode=""):
    OUT.mkdir(parents=True, exist_ok=True)
    frames = OUT / "frames"
    frames.mkdir(exist_ok=True)
    for old in frames.glob("*.png"):
        old.unlink()
    caps = captions()
    vertical = mode == "dub"
    W_, H_ = (1080, 1920) if vertical else (W, H)
    f_big, f_mid, f_small = (font(54), font(34), font(24)) if vertical else (font(30), font(22), font(14))
    n = len(list((BUILD / "demo_out" / "frames").glob("*.ppm")))
    chapter, line, lights = "", "", set()
    ci = 0
    names = []
    for k in range(n):
        t = k * FRAME_S * 1000.0
        while ci < len(caps) and caps[ci][0] <= t:
            _, lt, text = caps[ci]
            if lt == "#chapter":
                chapter = text
            else:
                line, lights = text, {s for s in lt.split(",") if s}
            ci += 1
        img = Image.new("RGB", (W_, H_), (8, 8, 15))
        d = ImageDraw.Draw(img)
        if vertical:                                   # 9:16: the screen big, the panel under it, the line at the bottom
            screen = Image.open(BUILD / "demo_out" / "frames" / f"{k:05d}.ppm").convert("RGB").resize((900, 900), Image.NEAREST)
            img.paste(screen, (90, 250))
            d.rectangle([88, 248, 991, 1151], outline=(38, 40, 55), width=3)
            d.text((90, 90), "BALSAS GROOVEBOX", font=f_big, fill=(216, 218, 227))
            d.text((90, 160), "FM-1 V0.10.0, 32 steps, 140 BPM", font=f_small, fill=(139, 143, 163))
            panel_layout.draw(d, lights, f_mid, f_small, origin=(46, 1215), scale=1.3)
            d.rectangle([0, 1810, W_, H_], fill=(16, 17, 26))
            d.rectangle([0, 1810, W_, 1814], fill=(0, 212, 255))
            if line:
                d.text((60, 1850), line[:46], font=f_small, fill=(216, 218, 227))
        else:
            screen = Image.open(BUILD / "demo_out" / "frames" / f"{k:05d}.ppm").convert("RGB").resize((480, 480), Image.NEAREST)
            img.paste(screen, (50, 110))
            d.rectangle([48, 108, 531, 591], outline=(38, 40, 55), width=2)
            d.text((50, 30), "BALSAS GROOVEBOX", font=f_big, fill=(216, 218, 227))
            d.text((50, 72), "FM-1 V0.10.0", font=f_small, fill=(139, 143, 163))
            if chapter:
                d.text((W - 50 - d.textlength(chapter, font=f_mid), 36), chapter, font=f_mid, fill=(0, 212, 255))
            panel_layout.draw(d, lights, f_mid, f_small, origin=(530, 118), scale=0.94)
            d.rectangle([0, 620, W, H], fill=(16, 17, 26))
            d.rectangle([0, 620, W, 623], fill=(0, 212, 255))
            if line:
                d.text((50, 650), line, font=f_mid, fill=(216, 218, 227))
        img.save(frames / f"frame{k:05d}.png")
        names.append(k)
    return n


def encode(n, mode=""):
    norm = OUT / "audio_norm.wav"
    g = normalise(BUILD / "demo_out" / "audio.wav", norm)
    fps = 1.0 / FRAME_S
    name = {"song": "balsas-groovebox-demo-song", "dub": "balsas-groovebox-dubstep"}.get(mode, "balsas-groovebox-demo")
    mp4 = OUT / f"{name}.mp4"
    run(["ffmpeg", "-y", "-loglevel", "error", "-framerate", f"{fps:.4f}", "-i", str(OUT / "frames" / "frame%05d.png"), "-i", str(norm),
         "-c:v", "libx264", "-pix_fmt", "yuv420p", "-crf", "20", "-r", "30", "-c:a", "aac", "-b:a", "192k", "-ar", "44100", "-shortest", "-movflags", "+faststart", str(mp4)])
    # one audio file per chapter, for the page (the tour only)
    rows = [r for r in captions() if r[1] == "#chapter"] if not mode else []
    total = (n * FRAME_S)
    for i, (t, _, name) in enumerate(rows):
        a = t / 1000.0
        b = rows[i + 1][0] / 1000.0 if i + 1 < len(rows) else total
        run(["ffmpeg", "-y", "-loglevel", "error", "-i", str(norm), "-ss", f"{a:.2f}", "-t", f"{b - a:.2f}", "-c:a", "libmp3lame", "-b:a", "128k",
             str(OUT / f"{name.lower()}.mp3")])
    run(["ffmpeg", "-y", "-loglevel", "error", "-i", str(norm), "-c:a", "libmp3lame", "-b:a", "160k", str(OUT / f"{name}.mp3")])
    print(f"gain applied to the demo: {20 * math.log10(g):+.1f} dB; {mp4} {mp4.stat().st_size // 1024} KB")


if __name__ == "__main__":
    mode = "song" if "song" in sys.argv[1:] else "dub" if "dub" in sys.argv[1:] else ""
    build_demo(mode)
    count = compose(mode)
    encode(count, mode)
