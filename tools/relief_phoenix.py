#!/usr/bin/env python3
"""Gives Phoenix's flat 21:9 bezel some depth: the screen sits at the bottom of a
black recess, the birds bulge, the logo's letters are bevelled and the
instruction card becomes a thick plate. The big bird's wing passes in front of
the recess and throws its shadow on it.

    relief_phoenix.py flat_bezel.png phoenix219.png

Run it on the flat drawing (phoenix219.png before this tool was added, in the
repository's history), never on its own result. It cuts the screen's opening
again: artwork/phoenix/default.lay places the game in it, at 92 % of its old
size. Needs numpy, scipy and Pillow.
"""
import sys
import numpy as np
from PIL import Image
from scipy import ndimage as nd

if len(sys.argv) != 3:
    sys.exit(__doc__)
BEZEL, OUT = sys.argv[1:3]
W, H = 3738, 1602
SCREEN = (1314.5, 62, 1107, 1478)       # the game, as in default.lay: left, top, width, height
WALL = 48                               # depth of the recess, as seen from the front
BIRDS = ((470, 148, 1296, 470), (396, 648, 852, 824), (582, 1054, 1038, 1230))
LOGO = (2510, 185, 3250, 480)           # the letters
GLOW = (2480, 150, 3275, 520)           # the letters and the glow around them
CARD = (2697, 725, 3071, 1431)

src = Image.open(BEZEL).convert('RGBA')
assert src.size == (W, H), 'the positions above only fit the supplied bezel'
flat = np.asarray(src).astype(np.float32)
art = flat[..., :3] * (flat[..., 3:] / 255)
bright = art.max(2)
yy, xx = np.mgrid[0:H, 0:W].astype(np.float32) + .5
CX, CY = SCREEN[0] + SCREEN[2] / 2, SCREEN[1] + SCREEN[3] / 2


def smooth(a, b, v):
    t = np.clip((v - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def soft(mask, radius):
    return nd.gaussian_filter(mask.astype(np.float32), radius)


def cast(mask, dx, dy, radius):
    """Shadow of a mask, thrown down and to the right."""
    return np.clip(nd.shift(soft(mask, radius), (dy, dx), order=0), 0, 1)


def depth(mask):
    return nd.distance_transform_edt(mask).astype(np.float32)


def within(area):
    x0, y0, x1, y1 = area
    return (xx > x0) & (xx < x1) & (yy > y0) & (yy < y1)


def inset(area):
    """Distance to the nearest edge of a rectangle, positive inside."""
    x0, y0, x1, y1 = area
    return np.minimum(np.minimum(xx - x0, x1 - xx), np.minimum(yy - y0, y1 - yy))


def rounded(half_w, half_h, r):
    """Signed distance to a rounded rectangle around the screen's centre."""
    qx, qy = np.abs(xx - CX) - half_w + r, np.abs(yy - CY) - half_h + r
    return np.hypot(np.maximum(qx, 0), np.maximum(qy, 0)) + np.minimum(np.maximum(qx, qy), 0) - r


LIGHT = np.array((-.42, -.66, .62)) / np.linalg.norm((-.42, -.66, .62))


def lit(height, ambient):
    """Gain and glint of a surface lit from the upper left; flat parts keep their colour."""
    dy, dx = np.gradient(height)
    d = (LIGHT[2] - dx * LIGHT[0] - dy * LIGHT[1]) / np.sqrt(dx * dx + dy * dy + 1)
    return ambient + (1 - ambient) * np.clip(d, 0, None) / LIGHT[2], np.clip((d - .86) / .14, 0, 1) ** 2


def shaded(a, mask, gain, glint, tint):
    m = mask[..., None]
    return a * (1 - m) + m * (a * gain[..., None] + glint[..., None] * np.array(tint))


# --- The birds: round bodies, feathers engraved along their black outlines ---
birds = np.zeros((H, W), bool)
for x0, y0, x1, y1 in BIRDS:
    s = np.s_[y0:y1, x0:x1]
    body = nd.binary_closing(np.pad(bright[s] > 45, 12), np.hypot(*np.mgrid[-5:6, -5:6]) <= 5.2)[12:-12, 12:-12]
    lab, _ = nd.label(nd.binary_fill_holes(body))
    birds[s] = lab == 1 + np.argmax(np.bincount(lab.ravel())[1:])       # not the stars
bird = np.clip(soft(birds, .7) * 1.6 - .3, 0, 1)
plump = soft(np.sqrt(np.minimum(depth(birds), 34) * 34) * birds, 3) * 1.05
lines = soft(np.where(birds, bright, 0), 1.3) / 255 * 3.2
gain, glint = lit(plump + lines, .30)
pic = shaded(art, bird, np.clip(gain, .25, 1.45), glint, (46, 52, 58))

# --- The logo: bevelled letters, their shadow on the glow ---
r, g, b = art[..., 0], art[..., 1], art[..., 2]
yellow = within(LOGO) & (r > 170) & (g > 170) & (b < 110)
letters = within(LOGO) & (r > 150) & (g > 150) & ~((b > 90) & (b < 200))
shadow = cast(letters, 9, 13, 6) * (1 - soft(letters, .6)) * within(GLOW)
pic *= (1 - .75 * shadow)[..., None]
gain, glint = lit(soft(np.minimum(depth(yellow), 7), 1), .35)
pic = shaded(pic, soft(yellow, .6) * yellow, np.clip(gain, .45, 1.2), glint, (40, 40, 110))

# --- The card: a plate, with its thickness showing below and on the right ---
card = np.clip(inset(CARD) + .5, 0, 1)
side = np.zeros((H, W), np.float32)
for k in range(1, 15):
    side = np.maximum(side, nd.shift(card, (k, k * .6), order=1) * (1 - .045 * k))
side *= 1 - card
pic = pic * (1 - np.clip(side * 1.5, 0, 1))[..., None] + side[..., None] * np.array((0, 50, 86))
gain, _ = lit(np.clip(inset(CARD), 0, 7) * .8, .4)
sheen = 1.13 - .3 * np.clip((yy - CARD[1]) / 706 * .8 + (xx - CARD[0]) / 374 * .2, 0, 1)
pic = shaded(pic, card, np.clip(gain, .5, 1.5) * sheen, np.zeros((H, W), np.float32), (0, 0, 0))

# --- The recess: from the screen (near 0) to the bezel (near 1) ---
glass = rounded(SCREEN[2] / 2, SCREEN[3] / 2, 34)
rim = rounded(SCREEN[2] / 2 + WALL, SCREEN[3] / 2 + WALL, 62)
near = np.clip(glass / np.maximum(glass - rim, 1e-3), 0, 1)
gy, gx = np.gradient(rim)
# The bottom wall catches the light from above, the top one is in the shadow.
face = .5 + .5 * np.clip(gy / np.maximum(np.hypot(gx, gy), 1e-3), -1, 1)
grain = 1 + .10 * soft(np.random.default_rng(3).normal(0, 1, (H, W)), .8)
wall = (.30 + .70 * face) * (.30 + .70 * near ** 1.2) * (1 - .45 * np.exp(-np.maximum(glass, 0) / 7)) * grain
lip = np.exp(-((rim + 3.5) / 3.2) ** 2) * (.25 + .75 * face) * .22
recess = wall[..., None] * np.array((66, 69, 77)) + lip[..., None] * np.array((85.4, 88.1, 95.3))
recess *= (1 - .85 * cast(birds, 14, 24, 7))[..., None]

# The flat bezel's own edge, around its old opening, goes away under the recess.
pic *= (~((np.abs(xx - CX) < 660) & (rim < 12)) | (bird > 0))[..., None]
k = (smooth(.8, -.8, rim) * (1 - bird))[..., None]
pic = pic * (1 - k) + recess * k

# --- The opening: clear, but for the shadow of the recess on the game's edges ---
opening = smooth(.8, -.8, glass) * (1 - bird)
x, y = xx - SCREEN[0], np.maximum(yy - SCREEN[1], 0)
shade = 1 - (1 - .50 * np.exp(-y / 20)) * (1 - .38 * np.exp(-np.maximum(x, 0) / 15)) \
    * (1 - .38 * np.exp(-np.maximum(SCREEN[2] - x, 0) / 15))
alpha = 1 - opening * (1 - shade)
light = pic * (1 - opening)[..., None] / np.maximum(alpha, 1e-3)[..., None]
out = np.dstack([light, alpha * 255])
Image.fromarray(np.clip(out + .5, 0, 255).astype(np.uint8)).save(OUT, optimize=True)
