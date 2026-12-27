#!/usr/bin/env python3
"""Gives Galaxian's flat 21:9 bezel some depth: the screen sits in a black recess
whose lip throws a shadow on the drawing, and the planets are shaded like balls.

    relief_bezel.py flat_bezel.png galaxian_bezel_wide.png

Run it on the flat drawing (galaxian_bezel_wide.png before this tool was added,
in the repository's history), never on its own result. The opening does not move.
Needs numpy and Pillow.
"""
import sys
import numpy as np
from PIL import Image, ImageDraw, ImageFilter

if len(sys.argv) != 3:
    sys.exit(__doc__)
BEZEL, OUT = sys.argv[1:3]
W, H = 4096, 1755
# Opening of the screen in the bezel's pixels: centre, half sizes, corner radius.
CX, CY, HX, HY, RAD = 2050.5, 1006.0, 533.0, 711.0, 92.0
WALL, LIP = 27.0, 11.0           # depth of the recess, then its rounded lip
# Planets: x, y, radius, on the 2000-pixel-wide overview (refined below).
K = 4096 / 2000
PLANETS = [(126,109,55),(271,53,20),(522,77,35),(45,194,17),(139,326,22),(406,338,29),(531,267,28),
 (618,200,23),(679,193,22),(122,482,69),(668,438,43),(606,442,44),(543,578,64),(301,744,47),(588,766,38),(621,677,19),
 (685,675,19),(312,472,10),(453,92,12),(794,66,43),(1050,84,33),(1121,33,23),(1227,84,20),(1435,44,31),
 (1355,149,53),(1640,190,24),(1896,269,37),(1436,266,24),(1398,516,67),(1557,528,30),(1900,510,32),
 (1328,652,30),(1872,704,71),(1726,718,20),(1765,797,17),(1368,781,20),(1942,590,13),(1942,792,13),
 (1442,719,14),(1924,62,14),(1911,377,12),(1965,361,10),(1347,268,9)]
# Ringed planets: x, y, radius, ring's half length, half width, angle.
RINGED = [(314,230,33,69,20,-31),(295,559,30,58,14,-26),(1630,86,31,62,19,-21),(1747,420,52,108,26,-28),
          (517,411,15,33,9,-32),(949,38,15,31,10,-24),(1334,397,14,32,10,-27)]

src = Image.open(BEZEL).convert('RGBA')
assert src.size == (W, H), 'the positions below only fit the supplied bezel'
flat = Image.new('RGBA', src.size, (0, 0, 0, 255)); flat.alpha_composite(src)
art = np.asarray(flat.convert('L')).astype(np.float32)
yy, xx = np.mgrid[0:H, 0:W].astype(np.float32)

# Signed distance to the opening's edge, and the direction that leaves it.
qx, qy = np.abs(xx - CX) - (HX - RAD), np.abs(yy - CY) - (HY - RAD)
mx, my = np.maximum(qx, 0), np.maximum(qy, 0)
ln = np.hypot(mx, my)
dist = ln + np.minimum(np.maximum(qx, qy), 0) - RAD
ny = np.where(ln > 0, my / np.maximum(ln, 1e-3), 0) * np.sign(yy - CY)


def smooth(a, b, v):
    t = np.clip((v - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def planets_relief(a):
    """Shades the planets like balls and lets each one throw a shadow on the sky."""
    small = np.asarray(flat.convert('L').filter(ImageFilter.GaussianBlur(3))).astype(np.float32)
    mask = Image.new('L', (W, H), 0); ring = Image.new('L', (W, H), 0)
    dm, dr = ImageDraw.Draw(mask), ImageDraw.Draw(ring)
    shadow = Image.new('L', (W, H), 0); ds = ImageDraw.Draw(shadow)
    out = a.copy(); balls = []
    th = np.linspace(0, 2 * np.pi, 72, endpoint=False)
    for p in PLANETS + RINGED:
        x, y, r = (v * K for v in p[:3])
        best = (-1, x, y, r)                       # fit: ink inside the edge, black outside
        for dx in range(-6, 7, 2):
            for dy in range(-6, 7, 2):
                for d in range(-5, 6):
                    def at(q):
                        u = np.clip(x + dx + np.cos(th) * q, 0, W - 1).astype(int)
                        v = np.clip(y + dy + np.sin(th) * q, 0, H - 1).astype(int)
                        return small[v, u]
                    s = float((at(r + d - 3) - at(r + d + 5)).mean())
                    if s > best[0]:
                        best = (s, x + dx, y + dy, r + d)
        balls.append(best[1:])
        x, y, r = best[1:]
        dm.ellipse((x - r - 2, y - r - 2, x + r + 2, y + r + 2), fill=255)
        ox, oy = r * .10, r * .30                   # light from above
        ds.ellipse((x + ox - r * 1.08, y + oy - r * 1.08, x + ox + r * 1.08, y + oy + r * 1.08), fill=255)
        if len(p) > 3:
            t = np.linspace(0, 2 * np.pi, 200); al = np.radians(p[5]); L, S = p[3] * K, p[4] * K
            pts = [(x + L * np.cos(q) * np.cos(al) - S * np.sin(q) * np.sin(al),
                    y + L * np.cos(q) * np.sin(al) + S * np.sin(q) * np.cos(al)) for q in t]
            dr.line(pts, fill=255, width=int(max(14, r * .28)))
    m = np.asarray(mask.filter(ImageFilter.GaussianBlur(1))).astype(np.float32) / 255
    keep = np.maximum(m, np.asarray(ring).astype(np.float32) / 255)
    sh = np.asarray(shadow.filter(ImageFilter.GaussianBlur(11))).astype(np.float32) / 255
    out *= 1 - .88 * sh * (1 - keep)
    for x, y, r in balls:
        x0, x1, y0, y1 = int(max(0, x - r - 3)), int(min(W, x + r + 4)), int(max(0, y - r - 3)), int(min(H, y + r + 4))
        u, v = (xx[y0:y1, x0:x1] - x) / r, (yy[y0:y1, x0:x1] - y) / r
        rr = u * u + v * v; z = np.sqrt(np.clip(1 - rr, 0, 1)); s = np.s_[y0:y1, x0:x1]
        ink = a[s]; w = np.where(rr < 1.02, ink, 0)
        gx, gy = float((w * u).sum() / (w.sum() + 1)), float((w * v).sum() / (w.sum() + 1))
        g = np.hypot(gx, gy) + 1e-3                 # each planet keeps the side its drawing lights
        lx, ly, lz = gx / g * .62, gy / g * .62 - .25, .74
        lit = np.clip(u * lx + v * ly + z * lz, 0, 1)
        ball = ink * (.34 + .70 * lit) + (255 - ink) / 255 * 62 * lit ** 1.6
        k = np.clip(r + 2 - r * np.sqrt(rr), 0, 1)
        out[s] = out[s] * (1 - k) + np.clip(ball, 0, 255) * k
    return out


def frame(a):
    """Black recess around the screen and the shadow of its lip on the drawing."""
    edge = WALL + LIP
    down = np.clip(ny, -1, 1)
    # Shadow on the drawing: the same on the left and on the right, longer below.
    reach = 120 + 50 * np.maximum(down, 0) - 30 * np.maximum(-down, 0)
    d = dist - edge
    out = a * (.10 + .90 * smooth(0, 1, d / reach))
    # Walls: light from above, so the bottom wall catches it and the top one stays dark.
    t = np.clip(dist / WALL, 0, 1)
    wall = (38 + 26 * down) * t ** 1.3 + 3
    # Rounded lip: the light dies away softly, so no grey line runs around the screen.
    b = np.clip((dist - WALL) / LIP, 0, 1)
    ins = wall * (1 - .92 * b * b * (3 - 2 * b))
    k = np.clip(edge + .5 - dist, 0, 1)
    return out * (1 - k) + ins * k


grey = Image.fromarray(np.clip(frame(planets_relief(art)), 0, 255).astype(np.uint8))
alpha = src.getchannel('A')                         # the opening stays exactly the same
Image.merge('RGBA', (grey, grey, grey, alpha)).save(OUT, optimize=True)
