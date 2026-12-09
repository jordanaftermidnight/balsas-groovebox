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
import numpy as np  # noqa: E402
from PIL import ImageFilter, ImageFont  # noqa: E402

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


CHAPTER_TITLE = {"KEYS": "Play", "DRUMS": "Drums", "SEQUENCER": "Sequence", "ARP": "Arpeggiate", "EFFECTS": "Effects", "SONG": "Song mode", "DUBSTEP": "Dubstep"}
# the camera: (zoom, focus point in the panel's 1200 x 700 box) for a chapter; the default is the whole panel
CAMERA = {"DRUMS": (1.0, 600, 350), "SEQUENCER": (1.0, 600, 350), "SONG": (1.0, 600, 350), "DUBSTEP": (1.0, 600, 350)}
BUTTON_IDS = ["OCT-", "OCT+", "FX", "SEL", "ENV", "LFO", "EDIT", "GLO2", "HOME", "SAVE", "ARP", "SEQ", "PLAY", "REC"]
KNOB_OF_ENCODER = ["SELECT", "ALGORITHM", "K1", "K2", "K3", "K4", "PRESETS"]


def light_ids(mask):
    """the ids of the controls a light mask of leds.h lights: 0..13 the buttons, 14..40 the keys from the lowest F"""
    out = set()
    black = {k: label for k, label in zip(panel_layout.BLACK_KEYS, panel_layout.BLACK_LABELS)}
    for bit in range(42):
        if not (mask >> bit) & 1:
            continue
        if bit < 14:
            out.add(BUTTON_IDS[bit])
        elif bit < 41:
            k = bit - 14
            out.add(black.get(k, f"KEY{k}"))
        else:
            out.add("PLAY")
    return out


def frame_log():
    rows = []
    for line in (BUILD / "demo_out" / "frames.tsv").read_text().splitlines():
        n, lit, glow, enc = line.split("\t")
        rows.append((int(lit, 16), int(glow, 16), [int(x) for x in enc.split(",")]))
    return rows


def envelope(count, per_frame):
    """a loudness for each of `count` slices of the audio, 0..1"""
    with wave.open(str(BUILD / "demo_out" / "audio.wav")) as w:
        a = array.array("h", w.readframes(w.getnframes()))
    n = len(a) // 2
    out = []
    for i in range(count):
        seg = a[2 * int(i * n / count): 2 * int((i + 1) * n / count)]
        out.append(math.sqrt(sum(x * x for x in seg) / max(1, len(seg))))
    top = max(out) or 1
    return [v / top for v in out]


def smooth(t):
    t = max(0.0, min(1.0, t))
    return t * t * (3 - 2 * t)


def outline_text(img, xy, text, font, color, width=3):
    """the text as an outline only"""
    from PIL import ImageChops
    mask = Image.new("L", img.size, 0)
    ImageDraw.Draw(mask).text(xy, text, font=font, fill=255, stroke_width=width, stroke_fill=255)
    inner = Image.new("L", img.size, 0)
    ImageDraw.Draw(inner).text(xy, text, font=font, fill=255)
    ring = ImageChops.subtract(mask, inner)
    img.paste(Image.new("RGB", img.size, color), (0, 0), ring)


def compose(mode=""):
    import device_render
    OUT.mkdir(parents=True, exist_ok=True)
    frames = OUT / "frames"
    frames.mkdir(exist_ok=True)
    for old in frames.glob("*.png"):
        old.unlink()
    vertical = mode == "dub"
    FW, FH = (1080, 1920) if vertical else (1920, 1080)
    dev_w = 1040 if vertical else 1260                         # the panel's width on the picture at zoom 1
    ss = 2.0                                                   # drawn at twice the size, then reduced
    dev = device_render.Device(dev_w / panel_layout.W * ss)
    ink, dim, accent = (236, 238, 246), (140, 146, 168), (0, 212, 255)
    head = ImageFont.truetype("/System/Library/Fonts/Avenir Next.ttc", 76 if not vertical else 74, index=9)       # Heavy Italic
    sub = ImageFont.truetype("/System/Library/Fonts/Avenir Next.ttc", 30 if not vertical else 28, index=5)        # Medium
    chap = ImageFont.truetype("/System/Library/Fonts/Avenir Next.ttc", 34, index=2)                              # Demi Bold
    cap = ImageFont.truetype("/System/Library/Fonts/Avenir Next.ttc", 36 if not vertical else 36, index=5)
    caps = captions()
    log = frame_log()
    n = min(len(log), len(list((BUILD / "demo_out" / "frames").glob("*.ppm"))))
    env = envelope(n, 1)
    chapters = [(t / 1000.0, text) for t, lights, text in caps if lights == "#chapter"]
    lines = [(t / 1000.0, text) for t, lights, text in caps if lights != "#chapter"]
    # the background: dark, with a soft light behind the panel
    bg = Image.new("RGB", (FW, FH))
    yy, xx = np.mgrid[0:FH, 0:FW].astype(np.float32)
    cx, cy = FW * 0.5, FH * (0.58 if vertical else 0.55)
    glow = np.exp(-(((xx - cx) / (FW * 0.55)) ** 2 + ((yy - cy) / (FH * 0.45)) ** 2))[:, :, None]
    arr = np.array([9, 10, 17], np.float32) + glow * np.array([6, 24, 34], np.float32)
    bg = Image.fromarray(np.clip(arr, 0, 255).astype(np.uint8), "RGB")
    total_s = n * FRAME_S
    knob_base = {"MASTER": 130.0}
    for k in range(n):
        t = k * FRAME_S
        lit_mask, glow_mask, enc = log[k]
        angles = dict(knob_base)
        for i, name in enumerate(KNOB_OF_ENCODER):
            angles[name] = (20.0 + 12.0 * enc[i]) % 360
        screen = Image.open(BUILD / "demo_out" / "frames" / f"{k:05d}.ppm")
        raw = dev.frame(screen, lit=light_ids(lit_mask), glow=light_ids(glow_mask) - light_ids(lit_mask), angles=angles)
        # which chapter, which line
        ci = max([i for i, (ct, _) in enumerate(chapters) if ct <= t] or [0])
        chapter = chapters[ci][1] if chapters else ""
        line = ""
        for lt, text in lines:
            if lt <= t:
                line = text
        # the camera
        z, fx, fy = 1.0, panel_layout.W / 2, panel_layout.H / 2
        if chapter in CAMERA and ci < len(chapters):
            z1, x1, y1 = CAMERA[chapter]
            u = smooth((t - chapters[ci][0]) / 0.9)
            z, fx, fy = 1 + (z1 - 1) * u, fx + (x1 - fx) * u, fy + (y1 - fy) * u
        w_px = int(dev_w * z)
        dev_img = raw.resize((w_px, int(w_px * panel_layout.H / panel_layout.W)), Image.LANCZOS)
        scale = w_px / panel_layout.W
        oy_default = 176 if not vertical else 1060
        ox = int(FW / 2 - fx * scale)
        oy = int(oy_default + (panel_layout.H / 2 - fy) * scale * 0 + (FH * 0.0)) if z == 1.0 else int(FH * 0.52 - fy * scale)
        if z == 1.0:
            ox = (FW - w_px) // 2
            oy = oy_default
        frame = bg.copy().convert("RGBA")
        shadow = Image.new("RGBA", frame.size, (0, 0, 0, 0))
        sh = Image.new("L", frame.size, 0)
        ImageDraw.Draw(sh).rounded_rectangle((ox + 20, oy + 40, ox + w_px - 20, oy + dev_img.height + 30), radius=int(60 * scale), fill=170)
        shadow.putalpha(sh.filter(ImageFilter.GaussianBlur(42)))
        frame.alpha_composite(shadow)
        frame.alpha_composite(dev_img, (ox, oy)) if ox >= 0 and oy >= 0 else frame.paste(dev_img, (ox, oy), dev_img)
        img = frame.convert("RGB")
        d = ImageDraw.Draw(img)
        if vertical:                                            # the screen as a close-up above the panel
            bz = 720
            frame_box = (180 - 22, 330 - 22, 180 + bz + 22, 330 + bz + 22)
            d.rounded_rectangle(frame_box, radius=46, fill=(4, 4, 8), outline=(70, 74, 96), width=3)
            img.paste(screen.convert("RGB").resize((bz, bz), Image.NEAREST), (180, 330))
            d = ImageDraw.Draw(img)
        # the heading
        if vertical:
            d.text((70, 90), "BALSAS", font=head, fill=ink)
            outline_text(img, (70 + d.textlength("BALSAS ", font=head), 90), "GROOVEBOX", head, accent)
            d.text((74, 190), "Firmware for the M-VAVE FM-1", font=sub, fill=dim)
        else:
            d.text((90, 56), "BALSAS", font=head, fill=ink)
            outline_text(img, (90 + d.textlength("BALSAS ", font=head), 56), "GROOVEBOX", head, accent)
            d.text((94, 146), "Firmware for the M-VAVE FM-1", font=sub, fill=dim)
        if chapter:
            label = f"{ci + 1:02d}  {CHAPTER_TITLE.get(chapter, chapter).upper()}"
            if vertical:
                d.text((74, 260), label, font=chap, fill=accent)
            else:
                d.text((FW - 90 - d.textlength(label, font=chap), 84), label, font=chap, fill=accent)
        # the caption and the waveform
        if vertical:
            by0, by1, bw0, bw1 = 1700, 1750, 70, FW - 70
            cap_xy = (70, 1800)
        else:
            by0, by1, bw0, bw1 = 1002, 1050, 90, FW - 90
            cap_xy = (90, 930)
        if line:
            d.text(cap_xy, line[:70], font=cap, fill=ink)
        bars = 120 if not vertical else 90
        step = (bw1 - bw0) / bars
        for b in range(bars):
            lo, hi = int(b * n / bars), max(int(b * n / bars) + 1, int((b + 1) * n / bars))
            v = max(env[lo:hi])
            h = 3 + v * (by1 - by0 - 3)
            x = bw0 + b * step
            played = (b + 0.5) / bars <= t / total_s
            d.rounded_rectangle((x, (by0 + by1) / 2 - h / 2, x + step * 0.62, (by0 + by1) / 2 + h / 2), radius=2, fill=accent if played else (46, 50, 68))
        img.save(frames / f"frame{k:05d}.png")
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
