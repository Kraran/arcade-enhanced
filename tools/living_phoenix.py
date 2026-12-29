#!/usr/bin/env python3
"""What Phoenix's 21:9 bezel needs to come alive (src/core/phoenix_bezel.h): its birds
cut out, their flames, the logo and the card without the stars around them, the wall
of the recess without the big bird's shadow, and what the light of the screen does to
all of them, from the side, from below and from above.

    living_phoenix.py flat_bezel.png out_folder

The first is the flat drawing relief_phoenix.py works on; that script does the reliefs
here too. Writes pieces.png and cadre-{cote,bas,haut}.png in out_folder
(artwork/phoenix_hd). The places in pieces.png are those of phoenix_bezel.h. Needs
numpy, scipy and Pillow.
"""
import os
import runpy
import sys
import tempfile
import numpy as np
from PIL import Image
from scipy import ndimage as nd

if len(sys.argv) != 3:
    sys.exit(__doc__)
FLAT, OUT = sys.argv[1:3]
os.makedirs(OUT, exist_ok=True)
with tempfile.TemporaryDirectory() as tmp:
    sys.argv = ['relief_phoenix.py', FLAT, os.path.join(tmp, 'relief.png')]
    R = runpy.run_path(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'relief_phoenix.py'))
W, H, xx, yy, soft, smooth, art, pic = (R[k] for k in ('W', 'H', 'xx', 'yy', 'soft', 'smooth', 'art', 'pic'))
birds, bird, yellow, card, wall, rim, glass = (R[k] for k in ('birds', 'bird', 'yellow', 'card', 'wall', 'rim', 'glass'))

# The cells of pieces.png: left, top, width, height.
BIRD = (886, 460)                       # the big bird, around its middle; the small ones at SMALL
SMALL = (490, 254)
FIRE = (443, 230)
CELLS = {'plain': (0, 0), 'side': (0, 460), 'below': (0, 920), 'above': (0, 1380)}
SMALL_X, FIRE_X = 890, 1384
LOGO, CARD, WALL = (2440, 110, 3315, 560), (2680, 710, 3100, 1450), (1262, 90, 1318, 340)
LOGO_AT, HALO_AT, LETTERS_AT, CARD_AT, PAPER_AT, WALL_AT = (0, 1850), (880, 2420), (0, 2304), (1384, 930), (1384, 1674), (1850, 930)
sheet = np.zeros((2880, 2048, 4), np.float32)


def put(at, rgb, alpha=None):
    """A cell. Without alpha it is one to add: black where it does nothing."""
    h, w = rgb.shape[:2]
    a = np.ones((h, w), np.float32) if alpha is None else alpha
    sheet[at[1]:at[1] + h, at[0]:at[0] + w] = np.dstack([np.clip(rgb, 0, 1), np.clip(a, 0, 1)])


def cut(a, box):
    return a[box[1]:box[3], box[0]:box[2]]


# --- Which way each point of the reliefs faces ---
plate = np.clip(R['inset'](R['CARD']), 0, 7) * .8 * (card > 0)
height = R['plump'] + .6 * R['lines'] + soft(np.minimum(R['depth'](yellow), 7), 1) * soft(yellow, .6) + plate
v, u = np.gradient(height)
nz = 1 / np.sqrt(1 + u * u + v * v)
nx, ny = -u * nz, -v * nz
colour = pic / 255
inward = np.where(xx < W / 2, 1, -1).astype(np.float32)


def lit(lx, ly, lz):
    lam = np.clip(nx * lx * inward + ny * ly + nz * lz - .08, 0, None) / .92
    return colour * lam[..., None] * 1.25 + (np.clip(lam, 0, 1) ** 8 * .30 * (colour.max(2) > .15))[..., None]


SIDES = {'side': (.88, 0, .40), 'below': (.12, .86, .40), 'above': (.12, -.86, .40)}
lights = {k: lit(*d) for k, d in SIDES.items()}

# --- The birds ---
lab, n = nd.label(birds)
found = sorted(((s, i + 1) for i, s in enumerate(nd.find_objects(lab)) if (s[1].stop - s[1].start) > 300), key=lambda f: f[0][0].start)
assert len(found) == 3
boxes = [(s[1].start, s[0].start, s[1].stop, s[0].stop) for s, _ in found]
print('birds:', boxes)
MIDDLE, TOP = (boxes[0][0] + boxes[0][2]) / 2, boxes[0][1]
print('the big one: middle', MIDDLE, 'top', TOP)
for index, size, left in ((0, BIRD, 0), (1, SMALL, SMALL_X)):
    x0, y0, x1, y1 = boxes[index]
    k = (x1 - x0) / (boxes[0][2] - boxes[0][0])                 # its size, the big one's being 1
    x, y = (x0 + x1) / 2 - 443 * k, y0 - 108 * k                # 108 over its head, for the flames
    own = soft(lab == found[index][1], .7)
    own = np.clip(own * 1.6 - .3, 0, 1)

    def take(a):
        # Out of the picture: nothing. Averaged with its alpha.
        im = Image.fromarray(np.pad(a.astype(np.float32), 64))
        return np.asarray(im.resize(size, Image.BICUBIC, (x + 64, y + 64, x + 64 + 886 * k, y + 64 + 460 * k)))
    a = np.clip(take(own), 0, 1)
    over = np.dstack([take(colour[..., c] * own) for c in range(3)])
    put((left, 0), over / np.maximum(a, 1e-3)[..., None], a)
    for name, light in lights.items():
        put((left, CELLS[name][1]), np.dstack([take(light[..., c] * own) for c in range(3)]))
    if index == 0:
        shape = np.asarray(Image.fromarray(a).resize(FIRE, Image.BOX))
    print('size', index, round(k, 4))

# --- Their flames: 4 pictures that go round, tongues rising from the feathers ---
rng = np.random.default_rng(11)
fw, fh = FIRE


def noise(sx, sy, sz):
    """Goes round in time; heavier than a step up in one picture."""
    n = nd.gaussian_filter(rng.normal(0, 1, (4, fh, fw)), (sz, sy, sx), mode=('wrap', 'nearest', 'nearest'))
    return n / n.std()


tall, sway, fine = noise(5, 14, .5), noise(7, 9, .5), noise(2.2, 5, .3)
py, px = np.mgrid[0:fh, 0:fw].astype(np.float32)
source = np.clip(shape * 1.2, 0, 1)
for f in range(4):
    heat = np.zeros((fh, fw), np.float32)
    reach = np.clip(26 + 15 * tall[f] + 7 * fine[f], 5, 62)
    for h in range(0, 62, 1):
        up = nd.map_coordinates(source, [py + h, px + sway[f] * h * .16], order=1)
        heat = np.maximum(heat, up * np.clip(1 - h / reach, 0, 1))
    # Darker veins run through it: a bird of fire, not a white one.
    heat = nd.gaussian_filter(heat, .8) * np.clip(.70 + .20 * fine[f] + .13 * tall[f], .22, 1.05)
    fire = np.dstack([np.clip(heat * 2.0, 0, 1), np.clip(heat * 1.25 - .22, 0, 1) ** 1.2, np.clip(heat * 1.1 - .62, 0, 1) ** 1.3])
    fade = np.minimum(np.minimum(px, fw - 1 - px), np.minimum(py, fh - 1 - py)) / 8
    put((FIRE_X, FIRE[1] * f), fire * np.clip(fade, 0, 1)[..., None])

# --- The logo, without the stars, its glow apart ---
flat, shaded = cut(art, LOGO), cut(pic, LOGO)
bright = flat.max(2)
dark = bright < 42
parts, _ = nd.label(dark)
outside = parts == parts[0, 0]
ink = (bright > 185) | (dark & ~outside & (nd.uniform_filter(dark.astype(np.float32), 5) > .5))
ink = nd.binary_opening(ink, np.ones((3, 3)))
parts, _ = nd.label(nd.binary_closing(ink, np.ones((5, 5))))
ink = nd.binary_fill_holes(parts == 1 + np.argmax(np.bincount(parts.ravel())[1:]))
ink &= nd.binary_dilation(nd.binary_opening(ink, np.ones((13, 13))), np.ones((9, 9)))    # not the stars that touch it
solid = np.clip(soft(nd.binary_dilation(ink), .6) * 1.4 - .2, 0, 1)
away = nd.distance_transform_edt(~ink)
level = nd.median_filter(np.where(ink, 0, bright), 11) / 150
level = nd.gaussian_filter(np.where(away < 12, .95, level), 3)
band = np.clip(level, 0, 1) * (away < 46)
glow = np.array((104, 150, 152)) / 255
shade = np.where(away < 9, shaded.max(2) / np.maximum(bright, 1), 1)    # the letters' shadow on it
shade = np.clip(nd.gaussian_filter(np.where(ink, 1, np.clip(shade, .25, 1)), 1), 0, 1)
a = solid + (1 - solid) * band
rgb = shaded / 255 * solid[..., None] + glow * (shade * band * (1 - solid))[..., None]
put(LOGO_AT, rgb / np.maximum(a, 1e-3)[..., None], a)
halo = np.maximum(band, .9 * np.exp(-(away / 34) ** 2)) * np.clip(1 - (away - 30) / 34, 0, 1)
edge = np.minimum(np.minimum(np.arange(halo.shape[1]), np.arange(halo.shape[1])[::-1])[None], np.minimum(np.arange(halo.shape[0]), np.arange(halo.shape[0])[::-1])[:, None])
put(HALO_AT, np.repeat((halo * (1 - solid) * np.clip(edge / 20, 0, 1))[..., None], 3, 2))
letters = (flat.min(2) > 150) | (cut(yellow, LOGO))
put(LETTERS_AT, shaded / 255 * (soft(letters & ink, .6) * solid)[..., None])

# --- The card, and its paper alone ---
a = np.clip(cut(np.maximum(card, np.clip(R['side'] * 1.5, 0, 1)), CARD), 0, 1)
put(CARD_AT, cut(colour, CARD) / np.maximum(a, 1e-3)[..., None] * (a > .01)[..., None], a)
paper = smooth(45, 150, cut(art, CARD).max(2)) * cut(card, CARD)
put(PAPER_AT, np.repeat(paper[..., None], 3, 2))

# --- The left wall, where the big bird's wing and its shadow were ---
k = smooth(.8, -.8, rim)
lip = R['lip']
recess = wall[..., None] * np.array((66, 69, 77)) + lip[..., None] * np.array((85.4, 88.1, 95.3))
put(WALL_AT, cut(recess / 255, WALL), cut(k * smooth(-.8, .8, glass), WALL))
Image.fromarray((sheet * 255 + .5).astype(np.uint8)).save(os.path.join(OUT, 'pieces.png'), optimize=True)

# --- What the light of the screen does to what stays: the walls, the logo, the card ---
gy, gx = np.gradient(rim)
size = np.maximum(np.hypot(gx, gy), 1e-3)
gx, gy = gx / size, gy / size           # away from the screen
walls = k * smooth(-.8, .8, glass)
near = R['near']
still = np.clip(R['within'](R['LOGO']) * 1. + (card > 0) + (R['side'] > 0), 0, 1) * (bird < .01)
for name, facing, light in (('cote', np.abs(gx), 'side'), ('bas', np.clip(-gy, 0, 1), 'below'), ('haut', np.clip(gy, 0, 1), 'above')):
    grey = walls * (.05 + .36 * facing) * (1 - .5 * near)
    all_ = lights[light] * still[..., None] + grey[..., None]
    small = np.dstack([np.asarray(Image.fromarray(all_[..., c].astype(np.float32)).resize((1246, 534), Image.BOX)) for c in range(3)])
    Image.fromarray((np.clip(small, 0, 1) * 255 + .5).astype(np.uint8)).save(os.path.join(OUT, f'cadre-{name}.png'), optimize=True)
