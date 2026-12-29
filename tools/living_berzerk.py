#!/usr/bin/env python3
"""What Berzerk's 21:9 bezel needs to come alive (src/core/berzerk_bezel.h): what the
light of the screen does to its reliefs, from the side, from below and from above, and
what glows in its drawing: the rays, the clouds of fire, the explosion.

    living_berzerk.py flat_bezel.png out_folder

The first is the flat drawing relief_berzerk.py works on; that script does the shapes
here too. Writes cadre-{cote,bas,haut,lueur}.png in out_folder (artwork/berzerk_hd).
Needs numpy, scipy and Pillow.
"""
import os
import runpy
import sys
import tempfile
import numpy as np
from PIL import Image, ImageDraw
from scipy import ndimage as nd

if len(sys.argv) != 3:
    sys.exit(__doc__)
FLAT, OUT = sys.argv[1:3]
SMALL = (2667, 1143)                # a third: light is soft
os.makedirs(OUT, exist_ok=True)

with tempfile.TemporaryDirectory() as tmp:
    sys.argv = ['relief_berzerk.py', FLAT, os.path.join(tmp, 'relief.png')]
    R = runpy.run_path(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'relief_berzerk.py'))
W, H, xx, yy, soft, smooth = (R[k] for k in ('W', 'H', 'xx', 'yy', 'soft', 'smooth'))
GLASS, RIM, RULES, ROUND = (R[k] for k in ('GLASS', 'RIM', 'RULES', 'ROUND'))
hole, near, sides = R['hole'], R['near'], R['sides']
paint = R['art'] / 255 * R['alpha'][..., None]

# --- The characters' roundness: which way each point faces ---
gx, gy = np.zeros((H, W), np.float32), np.zeros((H, W), np.float32)
body = np.zeros((H, W), np.float32)
for corner, cut, bulge, points in R['CHARACTERS']:
    mask = R['outline'](corner, points)
    k = soft(mask, 1.2)
    ys, xs = np.where(mask)
    s = np.s_[max(0, ys.min() - 60):ys.max() + 60, max(0, xs.min() - 60):xs.max() + 60]
    t = np.clip(nd.distance_transform_edt((mask | hole)[s] if cut else mask[s]) / ROUND, 0, 1)
    v, u = np.gradient(nd.gaussian_filter(ROUND * np.sqrt(1 - (1 - t) ** 2), 4))
    gx[s] = gx[s] * (1 - k[s]) + 1.5 * bulge * u * k[s]
    gy[s] = gy[s] * (1 - k[s]) + 1.5 * bulge * v * k[s]
    body = np.maximum(body, k)
nz = 1 / np.sqrt(1 + gx * gx + gy * gy)
nx, ny = -gx * nz, -gy * nz

middle = (GLASS[0] + GLASS[2]) / 2
inward = np.where(xx < middle, 1, -1).astype(np.float32)
on_glass = (xx >= GLASS[0]) & (xx < GLASS[2]) & (yy >= GLASS[1]) & (yy < GLASS[3])
wall = sides.argmax(0)              # top, bottom, left, right


def write(pic, name):
    small = np.dstack([np.asarray(Image.fromarray(pic[..., c].astype(np.float32)).resize(SMALL, Image.BOX)) for c in range(3)])
    Image.fromarray((np.clip(small, 0, 1) * 255 + .5).astype(np.uint8)).save(os.path.join(OUT, f'cadre-{name}.png'), optimize=True)


# --- What the light of the screen does ---
for name, lx, ly, lz, faces in (('cote', .88, 0, .36, (2, 3)), ('bas', .10, .88, .36, (0,)), ('haut', .28, -.84, .36, (1,))):
    lam = np.clip(nx * lx * inward + ny * ly + nz * lz - .10, 0, None) / .90
    shine = np.clip(lam, 0, 1) ** 8 * body * (.25 + .75 * (paint.max(2) > .3))
    # Paint: its own colour, then the light's where it shines.
    pic = paint * lam[..., None] * 1.35 + shine[..., None] * np.array((.55, .58, .62), np.float32)
    pic = np.maximum(pic, .025 * body[..., None])
    # The walls: those that face the light, the most by the screen.
    facing = np.isin(wall, faces)
    lit = (.06 + .34 * facing) * (1 - .5 * near)
    behind = 1 - R['alpha']
    pic = pic + (behind * lit)[..., None]
    write(np.where(on_glass[..., None], 0, pic), name)

# --- What glows in the drawing ---
r, g, b = paint[..., 0], paint[..., 1], paint[..., 2]
yellow = (r > .55) & (g > .5) & (b < .55)
red = (r > .55) & (g < .5) & (b < .35)
white = paint.min(2) > .72
amount = np.where(yellow, 1, np.where(red, .95, np.where(white, .55, 0))).astype(np.float32)
# Not the floors, the card, the signature, the two robots far away.
floors = Image.new('L', (W, H))
d = ImageDraw.Draw(floors)
for points in ([(120, 1030), (560, 1030), (560, 1240), (120, 1240)], [(240, 1390), (1480, 1390), (1480, 1715), (240, 1715)],
               [(1330, 1450), (2560, 1450), (2560, 1715), (1330, 1715)]):
    d.polygon(points, fill=255)
keep = 1 - np.asarray(floors).astype(np.float32) / 255
for x, y, rx, ry in ((313, 1010, 108, 130), (3645, 830, 100, 85)):
    around = np.hypot((xx - x) / rx, (yy - y) / ry) < 1
    keep[around & ~yellow & ~(red & (g > .32))] = 0     # what is behind them stays
amount = nd.gaussian_filter(amount, .7) * keep * (1 - body) * R['alpha']
write(paint * amount[..., None], 'lueur')
