#!/usr/bin/env python3
"""Gives Gorf's flat 21:9 bezel some depth: the screen becomes a bulging tube, its
four sides curved, at the bottom of a black recess, and the dashboard comes out in
relief: bevelled keys, gauges under glass, raised strips, rank cards set in.

    relief_gorf.py flat_bezel.png gorf_bezel_21x9.png

Run it on the flat drawing (gorf_bezel_21x9.png before this tool was added, in the
repository's history), never on its own result. It cuts the screen's opening again:
artwork/gorf/default.lay places the game in it, at 95 % of its old size.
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
CX, CY = 1999.25, 890.0             # the game's centre
GAME = (976.0, 1301.0)              # its size, in default.lay too (there at full size)
HOLE = (1088.0, 1378.0)             # the recess, at the level of the dashboard
CORNER, BOW = 120.0, 26.0           # the tube: its corners' radius, how much its sides bulge
OLD = (1445, 196, 2553, 1581)       # the flat drawing's opening, filled in black first
NOTICE = (2215, 1579, 2520, 1592)   # the copyright line, kept clear of the shadow
KEY = 9.0                           # width of the keys' bevel

flat = Image.open(BEZEL).convert('RGBA')
if flat.size != FULL:
    sys.exit(f'{BEZEL}: expected {FULL[0]} x {FULL[1]}, got {flat.size[0]} x {flat.size[1]}')
half = np.asarray(flat.resize((W, H), Image.LANCZOS)).astype(np.float32)
art = half[..., :3] * half[..., 3:] / 255
art[OLD[1]:OLD[3], OLD[0]:OLD[2]] = 0
yy, xx = np.mgrid[0:H, 0:W].astype(np.float32) + .5
gain = np.ones((H, W), np.float32)
add = np.zeros((H, W, 3), np.float32)
veil = np.zeros((H, W), np.float32)  # shadow on what shows through: the lit cards, the screen


def smooth(a, b, v):
    t = np.clip((v - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def tube(size, r, bow):
    """Signed distance to a rounded rectangle with bulging sides, negative inside."""
    a, b = size[0] / 2, size[1] / 2
    u, v = np.clip((xx - CX) / a, -1, 1), np.clip((yy - CY) / b, -1, 1)
    qx = np.abs(xx - CX) - (a - r) + bow * v * v
    qy = np.abs(yy - CY) - (b - r) + bow * u * u
    return np.hypot(np.maximum(qx, 0), np.maximum(qy, 0)) + np.minimum(np.maximum(qx, qy), 0) - r


# --- The dashboard: each piece of the drawing, by its shape ---
ink = art.max(2) > 60
white = art.min(2) > 200


def gauge(s, y, x):
    """Domed glass in a metal ring."""
    h, w = y.shape
    r = max(h, w) / 2
    u, v = (x - w / 2) / r, (y - h / 2) / r
    rr = np.hypot(u, v)
    lit = np.clip(-.42 * u - .60 * v + .68 * np.sqrt(np.clip(1 - .8 * rr * rr, 0, 1)), 0, 1)
    ring = smooth(.90, .93, rr)
    inside = np.clip((1 - rr) * r + .5, 0, 1) * (1 - ring)
    gain[s] = (.75 + .55 * lit) * (1 - ring) + ring * (.98 - .55 * (u * .5 + v * .75) / np.maximum(rr, .1))
    glass = np.array([20, 27, 38], np.float32) * (.25 + 1.1 * lit)[..., None]
    glint = np.exp(-(((u + .34) / .26) ** 2 + ((v + .52) / .15) ** 2)) * 46
    dark = 1 - np.clip(art[s].max(2) / 60, 0, 1)
    add[s] = (glass * dark[..., None] + glint[..., None]) * inside[..., None]


def key(s, y, x):
    """Four bevels lit from above, a slightly hollow top, the key's side below it."""
    h, w = y.shape
    e = np.stack([y, h - y, x, w - x])
    bevel = np.array([1.0, .40, .80, .55], np.float32)[e.argmin(0)]
    v, u = (y - KEY) / max(h - 2 * KEY, 1), (x - KEY) / max(w - 2 * KEY, 1)
    k = smooth(KEY - 1, KEY + 1, e.min(0))
    gain[s] = bevel * (1 - k) + (1.02 - .34 * np.clip(v, 0, 1) - .08 * np.clip(u, 0, 1)) * k
    shine = np.exp(-((v - .16) / .12) ** 2) * smooth(0, .15, u) * smooth(0, .15, 1 - u) * 34
    add[s] = (shine * k)[..., None]
    side = np.s_[s[0].stop:min(H, s[0].stop + 6), s[1]]
    fade = np.linspace(45, 15, 6, dtype=np.float32)[:add[side].shape[0], None, None]
    add[side] = np.maximum(add[side], fade * ~ink[side][..., None])


def ranks(s, y, x):
    """The Space Rank board: a white plate, its six windows set in."""
    h, w = y.shape
    window = nd.binary_opening(~white[s], np.ones((25, 25)))
    deep = nd.shift(window.astype(np.float32), (9, 6), order=0)
    edge = np.minimum(np.minimum(y, h - y), np.minimum(x, w - x))
    plate = .93 - .10 * y / h
    plate[(edge < 5) & ((y > h - 6) | (x > w - 6))] = .55
    gain[s] = np.where(window, 1, plate)
    veil[s] = np.clip(nd.gaussian_filter(1 - deep, 4) * 1.2, 0, .72) * window
    add[s] = (nd.shift(window.astype(np.float32), (4, 0), order=0) * ~window * 25)[..., None]


def strip(s, y, x, inside):
    """Strips, lights and blocks: barely raised plates."""
    h = y.shape[0]
    r = min(7.0, h / 5)
    t = np.clip(nd.distance_transform_edt(np.pad(inside & ink[s], 1))[1:-1, 1:-1] / r, 0, 1)
    gy, gx = np.gradient(nd.gaussian_filter(r * np.sqrt(1 - (1 - t) ** 2), .8))
    lit = np.clip((.40 * gx + .75 * gy + .66) / np.sqrt(1 + gx * gx + gy * gy) / .66, .35, 1.3)
    gain[s] = np.where(inside, lit * (1 - .16 * y / h), gain[s])


pieces = nd.label(nd.binary_closing(np.pad(ink, 8), np.ones((7, 7)))[8:-8, 8:-8])[0]
boxes = [(i, s, s[0].stop - s[0].start, s[1].stop - s[1].start) for i, s in enumerate(nd.find_objects(pieces), 1)]
gauges = [(s[1].start, s[0].start) for i, s, h, w in boxes if 90 <= h <= 135 and 90 <= w <= 135]
hidden = []                         # gauges that touch the dotted cross between them
for i, s, h, w in boxes:
    if h < 14 or w < 14 or s[0].start < 4:
        continue
    y, x = np.mgrid[0:h, 0:w].astype(np.float32) + .5
    inside = pieces[s] == i
    b = white[s]
    ring = np.concatenate([b[2:4, 6:-6].ravel(), b[-4:-2, 6:-6].ravel(), b[6:-6, 2:4].ravel(), b[6:-6, -4:-2].ravel()])
    bevelled = ring.mean() > .8
    grey = art[s][ink[s]].std(1).mean() < 4
    if 90 <= h <= 135 and 90 <= w <= 135 and abs(h - w) < 8 and grey and not bevelled:
        gauge(s, y, x)
    elif inside.mean() > .93 and bevelled and h < 175 and w < 200:
        key(s, y, x)
    elif h > 560 and 2500 < s[1].start and s[1].stop < 2950:
        ranks(s, y, x)
    else:
        strip(s, y, x, inside)
        if 255 <= h <= 275 and 255 <= w <= 275:
            corners = [(s[1].start + ox, s[0].start + oy) for ox in (3, 144) for oy in (0, 145)]
            hidden += [c for c in corners if not any(abs(c[0] - q) < 9 and abs(c[1] - k) < 9 for q, k in gauges)]
for x0, y0 in hidden:
    gauge(np.s_[y0:y0 + 115, x0:x0 + 114], *np.mgrid[0:115, 0:114].astype(np.float32) + .5)

# --- The recess: from the screen (near 0) to the dashboard (near 1) ---
screen, rim = tube(GAME, CORNER, BOW), tube(HOLE, CORNER + 30, BOW * .8)
shade = .45 + .55 * smooth(0, 60, rim)
x0, y0, x1, y1 = NOTICE
shade[y0:y1, x0:x1] = np.maximum(shade[y0:y1, x0:x1], .9)
gain, add = gain * shade, add * shade[..., None]
gy, gx = np.gradient(nd.gaussian_filter(screen, 1.5))
ln = np.maximum(np.hypot(gx, gy), 1e-3)
nx, ny = gx / ln, gy / ln
near = np.clip(screen / np.maximum(screen - rim, 1e-3), 0, 1)
# The bottom wall catches the light from above, the top one is in the shadow.
wall = 4 + (58 + 30 * ny + 22 * np.maximum(ny, 0) + 4 * nx) * near ** 1.35
wall *= 1 - .30 * np.exp(-((near - 1) / .06) ** 2)
lip = np.clip(1 + screen / 26, 0, 1) ** 2 * (.34 + .30 * np.maximum(-ny, 0))  # shadow on the picture


# --- The full picture ---
def enlarge(a):
    return np.asarray(Image.fromarray(a.astype(np.float32)).resize(FULL, Image.BILINEAR))


big = np.asarray(flat)
A = big[..., 3].astype(np.float32) / 255
A[2 * OLD[1]:2 * OLD[3], 2 * OLD[0]:2 * OLD[2]] = 1
ink_left = np.ones_like(A)
ink_left[2 * OLD[1]:2 * OLD[3], 2 * OLD[0]:2 * OLD[2]] = 0
S = 1 - enlarge(veil)
cover = 1 - (1 - A) * S             # a shadow is black that hides part of the light behind
hole = np.clip(.5 - 2 * enlarge(rim), 0, 1)
glass = np.clip(.5 - 2 * enlarge(screen), 0, 1)
G, B, L = enlarge(gain) * ink_left * A * S, enlarge(wall), enlarge(lip)
alpha = cover * (1 - hole) + hole * (1 - glass) + hole * glass * L
planes = []
for c, tint in enumerate((.94, .98, 1.07)):         # walls of a slightly cold black
    drawn = np.clip(big[..., c] * G + enlarge(add[..., c]), 0, 255)
    light = drawn * (1 - hole) + B * tint * hole * (1 - glass)
    planes.append(Image.fromarray(np.clip(light / np.maximum(alpha, 1e-3) + .5, 0, 255).astype(np.uint8)))
planes.append(Image.fromarray(np.clip(alpha * 255 + .5, 0, 255).astype(np.uint8)))
Image.merge('RGBA', planes).save(OUT, optimize=True)
