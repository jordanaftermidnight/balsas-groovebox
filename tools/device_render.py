#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""The FM-1 drawn for the demo video: the whole front panel from tools/panel_layout.py, with soft light and shadow, the
screen of the firmware in the middle, the lights as the firmware's own light code makes them (lit buttons and keys glow),
and the knobs turning as the demo turns them. Needs Pillow and numpy.

    Device(scale).frame(screen_img, lit, angles)    ->  an RGBA image of the panel, 1200 * scale wide
"""
import math
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont

import panel_layout as pl

ACCENT = (0, 212, 255)
BODY_TOP, BODY_BOTTOM = (52, 56, 74), (26, 28, 40)
FONTS = {
    "label": ("/System/Library/Fonts/Avenir Next.ttc", 2),        # Demi Bold
    "button": ("/System/Library/Fonts/Avenir Next.ttc", 0),       # Bold
}


def _font(kind, size):
    path, index = FONTS[kind]
    try:
        return ImageFont.truetype(path, int(size), index=index)
    except OSError:
        return ImageFont.load_default()


def _gradient(w, h, top, bottom):
    t = np.linspace(0, 1, h, dtype=np.float32)[:, None, None]
    a = np.array(top, np.float32)[None, None, :]
    b = np.array(bottom, np.float32)[None, None, :]
    return np.repeat(a + (b - a) * t, w, axis=1)


def _rr_mask(size, box, r):
    m = Image.new("L", size, 0)
    ImageDraw.Draw(m).rounded_rectangle(box, radius=r, fill=255)
    return m


def _shadow(size, box, r, offset, blur, opacity):
    m = Image.new("L", size, 0)
    x0, y0, x1, y1 = box
    ImageDraw.Draw(m).rounded_rectangle((x0 + offset[0], y0 + offset[1], x1 + offset[0], y1 + offset[1]), radius=r, fill=int(255 * opacity))
    return m.filter(ImageFilter.GaussianBlur(blur))


def _paste_rgb(img, arr, mask, at=(0, 0)):
    tile = Image.fromarray(np.clip(arr, 0, 255).astype(np.uint8), "RGB")
    img.paste(tile, at, mask)


class Device:
    def __init__(self, scale=2.0):
        self.s = scale
        self.W, self.H = int(pl.W * scale), int(pl.H * scale)
        self.controls = {c["id"]: c for c in pl.controls()}
        self.base = self._build()
        self.glow = {}
        self._glows()

    # -- the still parts ---------------------------------------------------------------------------------------------
    def _build(self):
        s, W, H = self.s, self.W, self.H
        img = Image.new("RGBA", (W, H), (0, 0, 0, 0))
        body = _rr_mask((W, H), (0, 0, W - 1, H - 1), pl.layout()["body_r"] * s)
        arr = _gradient(W, H, BODY_TOP, BODY_BOTTOM)
        yy, xx = np.mgrid[0:H, 0:W].astype(np.float32)
        light = np.exp(-(((xx - 0.18 * W) / (0.55 * W)) ** 2 + ((yy - 0.05 * H) / (0.6 * H)) ** 2))[:, :, None]
        arr = arr + 26 * light                                                   # a soft light from the top left
        _paste_rgb(img, arr, body)
        d = ImageDraw.Draw(img)
        d.rounded_rectangle((1, 1, W - 2, H - 2), radius=pl.layout()["body_r"] * s, outline=(120, 126, 150, 150), width=max(2, int(1.5 * s)))   # the edge
        for g in pl.groups():                                                    # the recessed areas
            box = (g["x"] * s, g["y"] * s, (g["x"] + g["w"]) * s, (g["y"] + g["h"]) * s)
            r = g["r"] * s
            inner = _gradient(W, H, (16, 18, 26), (30, 33, 46))
            _paste_rgb(img, inner, _rr_mask((W, H), box, r))
            hi = Image.new("L", (W, H), 0)
            ImageDraw.Draw(hi).rounded_rectangle((box[0], box[1] + 3 * s, box[2], box[3] + 3 * s), radius=r, outline=110, width=max(2, int(1.2 * s)))
            hi = Image.composite(hi, Image.new("L", (W, H), 0), ImageChops_invert(_rr_mask((W, H), box, r)))   # only below the recess
            img.paste(Image.new("RGBA", (W, H), (150, 156, 180, 90)), (0, 0), hi)
        sc = pl.screen()                                                         # the screen's bezel
        box = (sc["x"] * s, sc["y"] * s, (sc["x"] + sc["w"]) * s, (sc["y"] + sc["h"]) * s)
        img.alpha_composite(Image.merge("RGBA", (Image.new("L", (W, H), 0),) * 3 + (_shadow((W, H), box, sc["r"] * s, (0, 6 * s), 10 * s, 0.6),)))
        _paste_rgb(img, np.zeros((H, W, 3), np.float32) + 4, _rr_mask((W, H), box, sc["r"] * s))
        d.rounded_rectangle(box, radius=sc["r"] * s, outline=(8, 9, 14), width=int(3 * s))
        d.rounded_rectangle((box[0] + 2, box[1] + 2, box[2] - 2, box[3] - 2), radius=sc["r"] * s, outline=(70, 74, 96, 120), width=max(1, int(s)))
        lab = _font("label", 15 * s)
        for c in pl.controls():
            if c["kind"] == "knob":
                self._knob(img, c)
                self._text(d, c["label"], c["x"] * s, (c["y"] + c["dy"]) * s, lab, (150, 156, 176), tracking=2.2 * s)
            elif c["kind"] == "button":
                self._button(img, c)
            elif c["kind"] in ("key", "black"):
                self._key(img, c)
        return img

    @staticmethod
    def _text(d, text, cx, cy, font, fill, tracking=0.0):
        widths = [d.textlength(ch, font=font) for ch in text]
        total = sum(widths) + tracking * (len(text) - 1)
        x = cx - total / 2
        for ch, w in zip(text, widths):
            d.text((x, cy), ch, font=font, fill=fill, anchor="lm")
            x += w + tracking

    def _knob(self, img, c):
        s, W, H = self.s, self.W, self.H
        cx, cy, r = c["x"] * s, c["y"] * s, c["r"] * s
        img.alpha_composite(Image.merge("RGBA", (Image.new("L", (W, H), 0),) * 3 + (self._blob((cx + 4 * s, cy + 9 * s), r * 1.05, 11 * s, 0.75),)))
        n = int(2 * r) + 2
        yy, xx = np.mgrid[0:n, 0:n].astype(np.float32)
        dx, dy = (xx - n / 2) / r, (yy - n / 2) / r
        rad = np.sqrt(dx * dx + dy * dy)
        shade = 1.0 - 0.45 * np.clip((dx * 0.6 + dy * 0.8) * 0.5 + 0.5, 0, 1)         # light from the top left
        ring = np.where(rad > 0.82, 0.55, 1.0)
        base = np.stack([42 * shade * ring, 45 * shade * ring, 58 * shade * ring], -1)
        cap = np.clip(1.4 - rad * 1.25, 0, 1)[:, :, None] * np.array([34, 36, 46], np.float32)
        m = Image.fromarray((np.clip(1.5 - rad, 0, 1) * 255 * (rad < 1.0)).astype(np.uint8), "L").filter(ImageFilter.GaussianBlur(0.8))
        _paste_rgb(img, base + cap * 0.6, m, (int(cx - n / 2), int(cy - n / 2)))
        ImageDraw.Draw(img).ellipse((cx - r, cy - r, cx + r, cy + r), outline=(8, 9, 14, 255), width=max(2, int(2 * s)))

    def _blob(self, centre, r, blur, opacity):
        m = Image.new("L", (self.W, self.H), 0)
        ImageDraw.Draw(m).ellipse((centre[0] - r, centre[1] - r, centre[0] + r, centre[1] + r), fill=int(255 * opacity))
        return m.filter(ImageFilter.GaussianBlur(blur))

    def _button(self, img, c):
        s, W, H = self.s, self.W, self.H
        box = (c["x"] * s, c["y"] * s, (c["x"] + c["w"]) * s, (c["y"] + c["h"]) * s)
        r = 11 * s
        img.alpha_composite(Image.merge("RGBA", (Image.new("L", (W, H), 0),) * 3 + (_shadow((W, H), box, r, (0, 5 * s), 5 * s, 0.7),)))
        _paste_rgb(img, _gradient(W, H, (82, 88, 112), (50, 54, 72)), _rr_mask((W, H), box, r))
        d = ImageDraw.Draw(img)
        d.rounded_rectangle(box, radius=r, outline=(24, 26, 36, 255), width=max(1, int(1.5 * s)))
        d.rounded_rectangle((box[0] + 2 * s, box[1] + 2 * s, box[2] - 2 * s, box[1] + 14 * s), radius=r - 2 * s, outline=(150, 156, 180, 70), width=max(1, int(s)))
        self._text(d, c["label"], (box[0] + box[2]) / 2, (box[1] + box[3]) / 2, _font("button", 15 * s), (214, 218, 230), tracking=0.6 * s)

    def _key(self, img, c):
        s, W, H = self.s, self.W, self.H
        box = (c["x"] * s, c["y"] * s, (c["x"] + c["w"]) * s, (c["y"] + c["h"]) * s)
        r = c["w"] * 0.5 * s
        white = c["kind"] == "key"
        img.alpha_composite(Image.merge("RGBA", (Image.new("L", (W, H), 0),) * 3 + (_shadow((W, H), box, r, (0, 7 * s), 6 * s, 0.7),)))
        top, bottom = ((190, 196, 214), (140, 146, 168)) if white else ((86, 92, 118), (52, 56, 76))
        _paste_rgb(img, _gradient(W, H, top, bottom), _rr_mask((W, H), box, r))
        d = ImageDraw.Draw(img)
        d.rounded_rectangle(box, radius=r, outline=(22, 24, 34, 255), width=max(1, int(1.5 * s)))
        d.rounded_rectangle((box[0] + 3 * s, box[1] + 3 * s, box[2] - 3 * s, box[1] + 22 * s), radius=r - 3 * s, outline=(255, 255, 255, 60), width=max(1, int(s)))
        cx = (box[0] + box[2]) / 2
        d.rounded_rectangle((cx - 4 * s, box[1] + 22 * s, cx + 4 * s, box[1] + 50 * s), radius=4 * s, fill=(18, 20, 30, 255))      # the slot
        self._text(d, c["label"], cx, box[3] - 16 * s, _font("label", 14 * s), (30, 34, 48) if white else (200, 206, 222), tracking=0.5 * s)

    def _glows(self):
        s = self.s
        for cid, c in self.controls.items():
            if c["kind"] not in ("button", "key", "black"):
                continue
            pad = 24 * s
            w, h = int(c["w"] * s + 2 * pad), int(c["h"] * s + 2 * pad)
            r = (11 * s) if c["kind"] == "button" else c["w"] * 0.5 * s
            halo = Image.new("L", (w, h), 0)
            ImageDraw.Draw(halo).rounded_rectangle((pad, pad, pad + c["w"] * s, pad + c["h"] * s), radius=r, fill=210)
            halo = halo.filter(ImageFilter.GaussianBlur(13 * s))
            lit = Image.new("L", (w, h), 0)
            ImageDraw.Draw(lit).rounded_rectangle((pad, pad, pad + c["w"] * s, pad + c["h"] * s), radius=r, fill=255)
            color = Image.new("RGBA", (w, h), ACCENT + (0,))
            glow = color.copy()
            glow.putalpha(halo)
            fill = Image.new("RGBA", (w, h), (120, 235, 255, 0))
            fill.putalpha(lit.point(lambda v: int(v * 0.62)))
            fd = ImageDraw.Draw(fill)                               # the label again, dark, so it can be read on the light
            if c["kind"] == "button":
                self._text(fd, c["label"], w / 2, h / 2, _font("button", 15 * s), (8, 30, 44, 255), tracking=0.6 * s)
            else:
                self._text(fd, c["label"], w / 2, pad + c["h"] * s - 16 * s, _font("label", 14 * s), (8, 30, 44, 255), tracking=0.5 * s)
            self.glow[cid] = (int(c["x"] * s - pad), int(c["y"] * s - pad), glow, fill)

    # -- one picture ---------------------------------------------------------------------------------------------------
    def frame(self, screen_img, lit=None, glow=None, angles=None):
        """screen_img: a 240 x 240 RGB image; lit, glow: sets of control ids (fully lit, a dim glow); angles: {knob id: degrees}"""
        s = self.s
        img = self.base.copy()
        sc = pl.screen()
        pad = 18 * s
        size = int((sc["w"] - 36) * s)
        scr = screen_img.convert("RGB").resize((720, 720), Image.NEAREST).resize((size, size), Image.LANCZOS)
        mask = _rr_mask((size, size), (0, 0, size - 1, size - 1), 14 * s)
        img.paste(scr, (int(sc["x"] * s + pad), int(sc["y"] * s + pad)), mask)
        sheen = Image.new("RGBA", (size, size), (255, 255, 255, 0))
        ImageDraw.Draw(sheen).polygon([(0, 0), (size * 0.62, 0), (0, size * 0.62)], fill=(255, 255, 255, 12))
        img.alpha_composite(sheen, (int(sc["x"] * s + pad), int(sc["y"] * s + pad)))
        d = ImageDraw.Draw(img)
        for cid, ang in (angles or {}).items():
            c = self.controls.get(cid)
            if not c:
                continue
            a = math.radians(ang - 90)
            cx, cy, r = c["x"] * s, c["y"] * s, c["r"] * s
            d.line((cx + math.cos(a) * r * 0.25, cy + math.sin(a) * r * 0.25, cx + math.cos(a) * r * 0.82, cy + math.sin(a) * r * 0.82), fill=(226, 230, 244, 255), width=max(3, int(3.2 * s)))
        for cid in (glow or ()):
            if cid in self.glow:
                x, y, g, f = self.glow[cid]
                weak = g.copy(); weak.putalpha(g.getchannel("A").point(lambda v: int(v * 0.35)))
                img.alpha_composite(weak, (x, y))
        for cid in (lit or ()):
            if cid in self.glow:
                x, y, g, f = self.glow[cid]
                img.alpha_composite(g, (x, y))
                img.alpha_composite(f, (x, y))
        return img


def ImageChops_invert(m):
    return m.point(lambda v: 255 - v)


if __name__ == "__main__":
    import sys
    dev = Device(1.6)
    src = Path(sys.argv[1]) if len(sys.argv) > 1 else Path(__file__).resolve().parents[1] / "docs" / "screens" / "seq_stop.png"
    bg = Image.new("RGBA", (dev.W + 120, dev.H + 120), (10, 11, 18, 255))
    bg.alpha_composite(dev.frame(Image.open(src), lit={"SEQ", "PLAY", "KEY9", "KEY14"}, glow={"HOME", "SAVE", "FX"}, angles={"K1": 40, "K2": 200, "MASTER": 120}), (60, 60))
    bg.convert("RGB").save(sys.argv[2] if len(sys.argv) > 2 else "device_test.png")
