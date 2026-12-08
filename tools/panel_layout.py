#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""The FM-1's panel as a drawing: where each knob, button and key is, for the demo video (tools/make_demo.py) and the site's
interactive panel (docs/panel-layout.json, written by `python3 tools/panel_layout.py`). Coordinates are in a 760 x 440 box."""
import json
from pathlib import Path

W, H = 760, 440
WHITE_KEYS = [0, 2, 4, 6, 7, 9, 11, 12, 14, 16, 18, 19, 21, 23, 24, 26]        # key numbers of the 16 white keys, as on the unit
BLACK_KEYS = [1, 3, 5, 8, 10, 13, 15, 17, 20, 22]
BLACK_LABELS = ["OP1", "OP2", "OP3", "OP4", "OP5", "OP6", "PIT", "GLO", "MONO", "POLY"]       # the labels beside the ten black keys


def controls():
    out = []
    knobs = [("MASTER", 50), ("SELECT", 140), ("ALGORITHM", 230), ("PRESETS", 320)]
    for label, x in knobs:
        out.append(dict(id=label, label=label, kind="knob", x=x, y=44, r=22))
    for i in range(4):
        out.append(dict(id=f"K{i + 1}", label=f"K{i + 1}", kind="knob", x=470 + i * 80, y=44, r=22))
    row1 = ["FX", "SEL", "ENV", "LFO", "EDIT", "GLO"]
    row2 = ["HOME", "SAVE", "ARP", "SEQ", "PLAY", "REC"]
    for i, label in enumerate(row1):
        out.append(dict(id=label, label=label, kind="button", x=300 + i * 74, y=118, w=62, h=34))
    for i, label in enumerate(row2):
        out.append(dict(id=label + ("2" if label == "GLO" else ""), label=label, kind="button", x=300 + i * 74, y=168, w=62, h=34))
    out.append(dict(id="OCT-", label="OCT-", kind="button", x=50, y=168, w=62, h=34))
    out.append(dict(id="OCT+", label="OCT+", kind="button", x=122, y=168, w=62, h=34))
    kw = 44
    x0 = 30
    for i, key in enumerate(WHITE_KEYS):
        out.append(dict(id=f"KEY{key}", label=str(i + 1), kind="key", x=x0 + i * kw, y=262, w=kw - 3, h=150, step=i + 1))
    for key, label in zip(BLACK_KEYS, BLACK_LABELS):
        left = WHITE_KEYS.index(key - 1)
        out.append(dict(id=label, label=label, kind="black", x=x0 + (left + 1) * kw - 14, y=262, w=26, h=92, key=key))
    return out


def draw(d, lit, font, small, origin=(0, 0), scale=1.0, palette=None):
    """draw the panel on a PIL ImageDraw; lit: ids to light"""
    pal = palette or dict(body=(24, 26, 36), edge=(70, 74, 92), text=(216, 218, 227), dim=(139, 143, 163), accent=(0, 212, 255), key=(222, 222, 214), black=(26, 27, 36))
    ox, oy = origin

    def P(x, y):
        return ox + x * scale, oy + y * scale

    d.rounded_rectangle([*P(0, 0), *P(W, H)], radius=10 * scale, fill=pal["body"], outline=pal["edge"], width=2)
    for c in controls():
        on = c["id"] in lit or c["label"] in lit and c["kind"] == "black"
        if c["kind"] == "knob":
            x, y = P(c["x"], c["y"])
            r = c["r"] * scale
            d.ellipse([x - r, y - r, x + r, y + r], outline=pal["accent"] if on else pal["edge"], width=4 if on else 2, fill=(30, 40, 52) if on else (34, 36, 48))
            d.line([x, y, x, y - r * 0.8], fill=pal["accent"] if on else pal["dim"], width=2)
            tw = d.textlength(c["label"], font=small)
            d.text((x - tw / 2, y + r + 4 * scale), c["label"], font=small, fill=pal["accent"] if on else pal["dim"])
        elif c["kind"] == "button":
            x, y = P(c["x"], c["y"])
            d.rounded_rectangle([x, y, x + c["w"] * scale, y + c["h"] * scale], radius=5 * scale, fill=pal["accent"] if on else (44, 47, 62), outline=pal["edge"])
            tw = d.textlength(c["label"], font=small)
            d.text((x + (c["w"] * scale - tw) / 2, y + (c["h"] * scale - 14) / 2), c["label"], font=small, fill=(8, 8, 15) if on else pal["text"])
        elif c["kind"] == "key":
            x, y = P(c["x"], c["y"])
            d.rectangle([x, y, x + c["w"] * scale, y + c["h"] * scale], fill=pal["accent"] if on else pal["key"], outline=pal["edge"])
            d.text((x + 4, y + c["h"] * scale - 18), c["label"], font=small, fill=(8, 8, 15))
    for c in controls():
        if c["kind"] == "black":
            on = c["id"] in lit
            x, y = P(c["x"], c["y"])
            d.rectangle([x, y, x + c["w"] * scale, y + c["h"] * scale], fill=pal["accent"] if on else pal["black"], outline=pal["edge"])
            tw = d.textlength(c["label"], font=small)
            d.text((x + (c["w"] * scale - tw) / 2 - 1, y + c["h"] * scale + 3), c["label"], font=small, fill=pal["accent"] if on else pal["dim"])


if __name__ == "__main__":
    out = Path(__file__).resolve().parents[1] / "docs" / "panel-layout.json"
    out.write_text(json.dumps(dict(width=W, height=H, controls=controls()), indent=1))
    print(f"{len(controls())} controls -> {out}")
