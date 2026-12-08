#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Render every screen of the instrument with the firmware's own view code (tools/render_screens.c) into docs/screens/*.png.

    venv/bin/python tools/make_screens.py

The pictures are drawn by the same functions the unit runs, with the same font, from realistic values: they are not
photographs. Needs a C compiler and Pillow."""
import subprocess
import sys
from pathlib import Path

from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / "docs" / "screens"
TMP = ROOT / "build" / "screens"
SCALE = 3


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    TMP.mkdir(parents=True, exist_ok=True)
    exe = ROOT / "build" / "render_screens"
    subprocess.run(["cc", "-std=gnu99", "-Wall", "-Wno-unused-function", "-I", str(ROOT / "firmware"), "-I", str(ROOT / "engine"),
                    "-o", str(exe), str(ROOT / "tools" / "render_screens.c")], check=True)
    subprocess.run([str(exe), str(TMP)], check=True)
    names = []
    for ppm in sorted(TMP.glob("*.ppm")):
        img = Image.open(ppm).convert("RGB").resize((240 * SCALE, 240 * SCALE), Image.NEAREST)
        img.save(OUT / (ppm.stem + ".png"))
        names.append(ppm.stem)
        if ppm.stem == "splash":                          # The Firmware Hub's card picture: the screen itself, 240 x 240
            Image.open(ppm).convert("RGB").save(ROOT / "docs" / "card.png", optimize=True)
    print(f"{len(names)} screens in {OUT}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
