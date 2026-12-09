#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""The FM-1's front panel as geometry: where each knob, button, key and the screen are, for the demo video
(tools/device_render.py) and the site's interactive panel (docs/panel-layout.json, written by `python3 tools/panel_layout.py`).
Coordinates are in a 1200 x 700 box. The arrangement is the unit's: the four encoders in a square at the left, the screen
in the middle, K1 to K4 in a row at the right, the two rows of buttons in a recessed group, OCT- and OCT+ in a small one, then
a row of ten keys over a row of sixteen, in the pattern of a piano's black and white keys."""
import json
from pathlib import Path

W, H = 1200, 700
WHITE_KEYS = [0, 2, 4, 6, 7, 9, 11, 12, 14, 16, 18, 19, 21, 23, 24, 26]        # key numbers of the 16 white keys, as on the unit
BLACK_KEYS = [1, 3, 5, 8, 10, 13, 15, 17, 20, 22]
BLACK_LABELS = ["OP1", "OP2", "OP3", "OP4", "OP5", "OP6", "PIT", "GLO", "MONO", "POLY"]       # the labels on the ten upper keys
PITCH = 68.4                                                                    # the distance between two keys
KEYS_X0 = 57.4                                                                  # the left edge of the first white key


def screen():
    return dict(x=314, y=53, w=287, h=287, r=34)


def groups():
    """the recessed areas: the buttons, the octave pair, the keys"""
    return [dict(id="buttons", x=649, y=197, w=482, h=178, r=26),
            dict(id="octave", x=70, y=306, w=188, h=68, r=22),
            dict(id="keys", x=45, y=418, w=1119, h=258, r=34)]


def controls():
    out = []
    for label, x, y in (("MASTER", 99, 113), ("SELECT", 229, 113), ("PRESETS", 99, 242), ("ALGORITHM", 229, 242)):
        out.append(dict(id=label, label=label, kind="knob", x=x, y=y, r=27, dy=-56))
    for i in range(4):
        out.append(dict(id=f"K{i + 1}", label=f"KNOB{i + 1}", kind="knob", x=685 + i * 137.3, y=113, r=27, dy=-56))
    row1 = ["FX", "SEL", "ENV", "LFO", "EDIT", "GLO"]
    row2 = ["HOME", "SAVE", "ARP", "SEQ", "PLAY", "REC"]
    for i, label in enumerate(row1):
        out.append(dict(id=label + ("2" if label == "GLO" else ""), label=label, kind="button", x=671 + i * 76, y=219, w=58, h=58))
    for i, label in enumerate(row2):
        out.append(dict(id=label, label=label, kind="button", x=671 + i * 76, y=295, w=58, h=58))
    out.append(dict(id="OCT-", label="OCT-", kind="button", x=86, y=312, w=62, h=56))
    out.append(dict(id="OCT+", label="OCT+", kind="button", x=180, y=312, w=62, h=56))
    for i, key in enumerate(WHITE_KEYS):                                         # the lower row: x, y is the pill's top left
        out.append(dict(id=f"KEY{key}", label=str(i + 1), kind="key", x=round(KEYS_X0 + PITCH * i + 6, 1), y=553, w=56.4, h=100, step=i + 1))
    for key, label in zip(BLACK_KEYS, BLACK_LABELS):                              # the upper row, between the keys below
        boundary = WHITE_KEYS.index(key - 1) + 1
        out.append(dict(id=label, label=label, kind="black", x=round(KEYS_X0 + PITCH * boundary - 28.2, 1), y=441, w=56.4, h=100, key=key))
    return out


def layout():
    return dict(width=W, height=H, body_r=58, screen=screen(), groups=groups(), controls=controls())


if __name__ == "__main__":
    out = Path(__file__).resolve().parents[1] / "docs" / "panel-layout.json"
    out.write_text(json.dumps(layout(), indent=1))
    print(f"{len(controls())} controls -> {out}")
