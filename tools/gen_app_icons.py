#!/usr/bin/env python3
"""
Cyberpol app icons for the launcher: simple line art, drawn at 4x with PIL
and downsampled, written as LVGL ALPHA_8BIT images (tinted with the theme
colour at draw time, like the logo).

    python3 tools/gen_app_icons.py   # writes components/ui/src/brand/icons_img.c

Each icon is a function drawing on a 36x36 grid (coordinates in final pixels).
"""
import math
import os
from PIL import Image, ImageDraw

from logo_dxf2assets import c_image

S = 36          # final size
SS = 4          # supersampling
LW = 2.2        # stroke width in final pixels


class Pen:
    def __init__(self):
        self.img = Image.new("L", (S * SS, S * SS), 0)
        self.d = ImageDraw.Draw(self.img)

    def _p(self, pts):
        return [(x * SS, y * SS) for x, y in pts]

    def line(self, *pts, w=LW):
        self.d.line(self._p(pts), fill=255, width=round(w * SS), joint="curve")
        r = w * SS / 2
        for x, y in self._p(pts):          # round caps
            self.d.ellipse((x - r, y - r, x + r, y + r), fill=255)

    def poly(self, pts, w=LW, fill=False):
        if fill:
            self.d.polygon(self._p(pts), fill=255)
        self.line(*(list(pts) + [pts[0]]), w=w)

    def circle(self, cx, cy, r, w=LW, fill=False):
        b = ((cx - r) * SS, (cy - r) * SS, (cx + r) * SS, (cy + r) * SS)
        if fill:
            self.d.ellipse(b, fill=255)
        else:
            self.d.ellipse(b, outline=255, width=round(w * SS))

    def arc(self, cx, cy, r, a0, a1, w=LW):
        b = ((cx - r) * SS, (cy - r) * SS, (cx + r) * SS, (cy + r) * SS)
        self.d.arc(b, a0, a1, fill=255, width=round(w * SS))

    def rect(self, x0, y0, x1, y1, w=LW, fill=False):
        b = (x0 * SS, y0 * SS, x1 * SS, y1 * SS)
        if fill:
            self.d.rectangle(b, fill=255)
        else:
            self.d.rectangle(b, outline=255, width=round(w * SS))

    def clear_circle(self, cx, cy, r):
        self.d.ellipse(((cx - r) * SS, (cy - r) * SS, (cx + r) * SS, (cy + r) * SS), fill=0)

    def done(self):
        return self.img.resize((S, S), Image.LANCZOS)


def drone(p):
    """Quadcopter seen from above, inside a radar ring segment."""
    c = 18
    for dx, dy in ((-1, -1), (1, -1), (-1, 1), (1, 1)):
        p.line((c + dx * 3, c + dy * 3), (c + dx * 9, c + dy * 9))
        p.circle(c + dx * 10.5, c + dy * 10.5, 5, w=1.6)
    p.rect(c - 3.5, c - 3.5, c + 3.5, c + 3.5, fill=True)


def gnss(p):
    """Satellite: body, two panels, antenna with signal arcs (drawn upright, turned 45 deg)."""
    p.rect(14.5, 14.5, 21.5, 21.5, fill=True)
    for x0 in (2, 25):
        p.rect(x0, 14, x0 + 9, 22, w=1.6)
        p.line((x0 + 4.5, 14), (x0 + 4.5, 22), w=1.2)
    p.line((11, 18), (14.5, 18), w=1.6)
    p.line((21.5, 18), (25, 18), w=1.6)
    p.line((18, 14.5), (18, 10), w=1.6)
    p.arc(18, 10, 4, 215, 325, w=1.6)
    p.arc(18, 10, 8, 225, 315, w=1.6)
    p.img = p.img.rotate(-45, resample=Image.BICUBIC, center=(18 * SS, 19 * SS))
    p.d = ImageDraw.Draw(p.img)


def level(p):
    """Spirit level: tube with bubble between two marks."""
    p.rect(3, 12, 33, 24)
    for x in (12, 24):
        p.line((x, 7), (x, 10), w=1.6)
        p.line((x, 26), (x, 29), w=1.6)
    p.circle(18, 18, 3.4, fill=True)


def copy(p):
    """Two sheets and a download arrow."""
    p.poly([(5, 4), (19, 4), (23, 8), (23, 26), (5, 26)], w=1.8)
    p.line((9, 11), (17, 11), w=1.6)
    p.line((9, 15), (19, 15), w=1.6)
    p.line((9, 19), (15, 19), w=1.6)
    p.rect(17, 20, 33, 33, fill=True)
    # arrow cut out of the filled block
    blk = Image.new("L", p.img.size, 0)
    d = ImageDraw.Draw(blk)
    q = lambda pts: [(x * SS, y * SS) for x, y in pts]
    d.polygon(q([(23.8, 22), (26.2, 22), (26.2, 26.5), (29, 26.5), (25, 31), (21, 26.5), (23.8, 26.5)]), fill=255)
    p.img.paste(0, mask=blk)


def decoder(p):
    """Key with a binary stub."""
    p.circle(11, 18, 7, w=2.4)
    p.circle(11, 18, 2.2, fill=True)
    p.line((18, 18), (33, 18), w=2.4)
    p.line((27, 18), (27, 24), w=2.2)
    p.line((32, 18), (32, 22), w=2.2)
    p.line((22, 18), (22, 22), w=2.2)


def ice(p):
    """Shield with a lock-out bar."""
    pts = [(18, 3), (31, 8), (30, 20), (18, 33), (6, 20), (5, 8)]
    p.poly(pts, w=2.2)
    p.rect(13, 16, 23, 25, fill=True)
    p.arc(18, 16, 4, 180, 360, w=2.0)
    p.clear_circle(18, 20, 1.4)


def biomon(p):
    """Heart outline crossed by an ECG trace."""
    pts = []
    for i in range(0, 361, 6):
        t = math.radians(i)
        x = 16 * math.sin(t) ** 3
        y = 13 * math.cos(t) - 5 * math.cos(2 * t) - 2 * math.cos(3 * t) - math.cos(4 * t)
        pts.append((18 + x * 0.92, 17 - y * 0.92))
    p.line(*pts, w=1.8)
    p.d.rectangle((2 * SS, 17 * SS, 34 * SS, 22 * SS), fill=0)
    p.line((1, 20), (10, 20), (13, 13), (17, 27), (21, 16), (23, 20), (35, 20), w=2.0)


def settings(p):
    """Gear."""
    c, ro, ri, n = 18, 15, 11.5, 8
    pts = []
    for k in range(n):
        a = 2 * math.pi * k / n
        for da, r in ((-0.22, ri), (-0.14, ro), (0.14, ro), (0.22, ri)):
            pts.append((c + r * math.cos(a + da), c + r * math.sin(a + da)))
    p.d.polygon([(x * SS, y * SS) for x, y in pts], fill=255)
    p.clear_circle(c, c, 8.5)
    p.circle(c, c, 4.2, w=2.2)


ICONS = [
    ("img_icon_drone", drone),
    ("img_icon_gnss", gnss),
    ("img_icon_level", level),
    ("img_icon_copy", copy),
    ("img_icon_decoder", decoder),
    ("img_icon_ice", ice),
    ("img_icon_biomon", biomon),
    ("img_icon_settings", settings),
]


def main():
    root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    out = os.path.join(root, "components/ui/src/brand/icons_img.c")
    prev = os.environ.get("ICON_PREVIEW")
    parts = ["/* Generated by tools/gen_app_icons.py - do not edit. */\n#include \"lvgl.h\"\n\n"]
    sheet = Image.new("L", (S * len(ICONS) + 4 * (len(ICONS) + 1), S + 8), 0)
    for i, (name, fn) in enumerate(ICONS):
        p = Pen()
        fn(p)
        img = p.done()
        parts.append(c_image(name, img))
        sheet.paste(img, (4 + i * (S + 4), 4))
    with open(out, "w") as f:
        f.write("".join(parts))
    if prev:
        sheet.resize((sheet.width * 4, sheet.height * 4), Image.NEAREST).save(prev)
    print("wrote", out)


if __name__ == "__main__":
    main()
