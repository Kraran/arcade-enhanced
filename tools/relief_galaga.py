#!/usr/bin/env python3
"""Gives Galaga's flat 21:9 bezel some depth: the screen sits in a black recess
whose lip throws a shadow on the drawing, the planets are shaded like balls, and
the creatures bulge and float above the blue streaks, with their shadow below.

    relief_galaga.py flat_bezel.png galaga_bezel_21x9.png

Run it on the flat drawing (galaga_bezel_21x9.png before this tool was added, in
the repository's history), never on its own result. It cuts the screen's opening
again: artwork/galaga/default.lay places the game in it, at 98 % of its old size.
Needs numpy, scipy and Pillow.

The light is worked out at half the picture's size, as a gain and an addition for
each point, then applied to the full drawing: its lines stay as sharp as before.
"""
import sys
import numpy as np
from PIL import Image
from scipy import ndimage as nd

if len(sys.argv) != 3:
    sys.exit(__doc__)
BEZEL, OUT = sys.argv[1:3]
FULL = (8000, 3429)
W, H = 4000, 1715                   # working size: all the lengths below are in its pixels
OPEN = (1500, 334, 2491, 1601.5)    # the screen's glass: left, top, right, bottom
CORNER, WALL, LIP = 40, 20.0, 8.0   # its corner radius, the depth of the recess, its rounded lip
NOTICE = (1840, 1622, 2170, 1646)   # Midway's copyright line, kept readable
PLANETS = [(207, 243, 71), (1213, 144, 100), (2712, 1470, 102), (3233, 828, 62),
           (812, 1452, 51), (3755, 853, 44), (2752, 142, 224)]      # x, y, radius

src = Image.open(BEZEL).convert('RGBA')
assert src.size == FULL, 'the positions above only fit the supplied bezel'
flat = Image.new('RGBA', FULL, (0, 0, 0, 255))
flat.alpha_composite(src)
flat = flat.convert('RGB')
art = np.asarray(flat.resize((W, H), Image.LANCZOS)).astype(np.float32)
yy, xx = np.mgrid[0:H, 0:W].astype(np.float32)


def smooth(a, b, v):
    t = np.clip((v - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def soft(mask, radius):
    return nd.gaussian_filter(mask.astype(np.float32), radius)


def cast(mask, dx, dy, radius):
    """Shadow of a mask, thrown down and to the right."""
    return np.clip(nd.shift(soft(mask, radius), (dy, dx), order=1), 0, 1)


def figures(disc):
    """The creatures' bodies: bright patches, with the blue and black they enclose."""
    r, g, b = art[..., 0], art[..., 1], art[..., 2]
    warm = ((r > 90) & (b < r * .75)) | ((g > 90) & (g > b * 1.4) & (g > r * 1.4))
    near, n = nd.label(nd.binary_dilation(warm, iterations=9))
    big = (nd.sum(warm, near, np.arange(n + 1)) > 800)[near]
    white = (art.min(2) > 120) & nd.binary_dilation(warm, iterations=6)
    body = nd.binary_closing((warm | white) & big, np.hypot(*np.mgrid[-7:8, -7:8]) <= 7.2)
    holes = nd.label(~body)[0]                      # small gaps only, not the tails' loops
    area = np.bincount(holes.ravel())
    area[0] = area.max()
    body |= (area < 500)[holes]
    return nd.binary_dilation(body, iterations=2) & (disc < .5), body


disc = np.zeros((H, W), np.float32)
for x, y, q in PLANETS:
    disc = np.maximum(disc, np.clip(q + 1.5 - np.hypot(xx - x, yy - y), 0, 1))
beast, body = figures(disc)

# Planets: balls lit from the upper left, the side their drawing shows in yellow.
gain = 1 - .85 * cast(disc, 8, 20, 9) * (1 - np.maximum(disc, nd.binary_dilation(body, iterations=2)))
add = np.zeros((H, W, 3), np.float32)
for x, y, q in PLANETS:
    s = np.s_[max(0, y - q - 3):min(H, y + q + 4), max(0, x - q - 3):min(W, x + q + 4)]
    u, v = (xx[s] - x) / q, (yy[s] - y) / q
    rr = u * u + v * v
    ink = art[s]
    lit = np.clip(-.50 * u - .42 * v + .76 * np.sqrt(np.clip(1 - rr, 0, 1)), 0, 1)
    tone = ink[(ink.max(2) > 90) & (rr < 1) & (u > -.1) & (ink[..., 2] < 90)].mean(0)
    dark = 1 - np.clip(ink.max(2) / 160, 0, 1)      # the night side is no longer pure black
    glow = (dark * (.05 + .30 * lit))[..., None] * tone + (lit ** 14 * 60)[..., None]
    k = np.clip(q + 1 - q * np.sqrt(rr), 0, 1)
    gain[s] = gain[s] * (1 - k) + (.36 + .84 * lit) * k
    add[s] = add[s] * (1 - k[..., None]) + glow * k[..., None]

# Creatures: rounded bodies, lit from above.
R = 15.0
t = np.clip(nd.distance_transform_edt(beast) / R, 0, 1)
gy, gx = np.gradient(soft(R * np.sqrt(1 - (1 - t) ** 2), 2.0))
gx, gy = 1.15 * gx, 1.15 * gy
lit = np.clip((.42 * gx + .62 * gy + .66) / np.sqrt(1 + gx ** 2 + gy ** 2), 0, 1)
k = soft(beast, .8)
sky = 1 - .88 * np.clip(cast(beast, 9, 22, 6) * 1.15, 0, 1) * (1 - k) * (1 - disc)
gain = gain * sky * (1 - k) + (.44 + .92 * lit) * k
add = add * (sky * (1 - k))[..., None] + ((art.max(2) > 90) * lit ** 12 * 70 * k)[..., None]

# Recess: signed distance to the opening's edge, and how much its side faces down.
cx, cy = (OPEN[0] + OPEN[2]) / 2, (OPEN[1] + OPEN[3]) / 2
qx = np.abs(xx + .5 - cx) - ((OPEN[2] - OPEN[0]) / 2 - CORNER)
qy = np.abs(yy + .5 - cy) - ((OPEN[3] - OPEN[1]) / 2 - CORNER)
mx, my = np.maximum(qx, 0), np.maximum(qy, 0)
ln = np.hypot(mx, my)
dist = ln + np.minimum(np.maximum(qx, qy), 0) - CORNER
down = np.where(ln > 0, my / np.maximum(ln, 1e-3), 0) * np.sign(yy - cy)
edge = WALL + LIP
# Shadow on the drawing, the same on both sides, longer below; what stands out rises above it.
reach = 95 + 25 * np.maximum(down, 0) - 35 * np.maximum(-down, 0)
shade = .18 + .82 * smooth(0, 1, (dist - edge) / reach)
shade = np.maximum(shade, np.maximum(disc, k) * .75 * smooth(0, 10, dist - edge))
x0, y0, x1, y1 = NOTICE
notice = np.zeros((H, W), bool)
notice[y0:y1, x0:x1] = art[y0:y1, x0:x1].min(2) > 60
shade = np.maximum(shade, nd.maximum_filter(notice, 5))
# Walls: the bottom one catches the light from above. The lip dies away softly, without a grey line.
wall = (42 + 30 * down) * np.clip(dist / WALL, 0, 1) ** 1.3 + 3
e = smooth(WALL, edge, dist)
k = np.clip(edge + .5 - dist, 0, 1)
gain = gain * shade * (1 - k)
add = add * (shade * (1 - k))[..., None] + (wall * (1 - .94 * e) * k)[..., None]


def enlarge(a):
    return np.asarray(Image.fromarray(a.astype(np.float32)).resize(FULL, Image.BILINEAR))


big = np.asarray(flat)
G = enlarge(gain)
planes = [Image.fromarray(np.clip(big[..., c] * G + enlarge(add[..., c]) + .5, 0, 255).astype(np.uint8))
          for c in range(3)]
alpha = Image.fromarray(np.clip(enlarge(dist) * 2 * 255 + 127.5, 0, 255).astype(np.uint8))
Image.merge('RGBA', (*planes, alpha)).save(OUT, optimize=True)
