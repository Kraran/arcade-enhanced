#!/usr/bin/env python3
"""What Satan's Hollow's 21:9 bezel needs to come alive (src/core/shollow_bezel.h):
the corners without their drawn flames, and what the light of the screen does
to the reliefs, from the side, from below and from above.

    living_shollow.py flat_without_flames.png relief_without_flames.png out_folder

The first is widen_shollow.py's drawing without its call to flames(), the
second what relief_shollow.py makes of it. Writes cadre-coins.png and
cadre-{cote,bas,haut}.png. Needs numpy, scipy and Pillow.
"""
import sys
import numpy as np
from PIL import Image
from scipy import ndimage as nd

if len(sys.argv) != 4:
    sys.exit(__doc__)
FLAT, RELIEF, OUT = sys.argv[1:4]
W, H = 7768, 3329
CORNER_W, CORNER_TOP = 1884, 2597       # where the flames are, on the left; the right one is its mirror place
SMALL = (2592, 1111)                    # a third: light is soft
SCREEN = (2904, 358, 1960, 2613)
WALL_X, WALL_Y = 112, 106

relief = Image.open(RELIEF).convert('RGBA')
assert relief.size == (W, H)
left = relief.crop((0, CORNER_TOP, CORNER_W, H))
right = relief.crop((W - CORNER_W, CORNER_TOP, W, H))
corners = Image.new('RGB', (2 * CORNER_W, H - CORNER_TOP))
corners.paste(left.convert('RGB'), (0, 0))
corners.paste(right.convert('RGB'), (CORNER_W, 0))
corners.resize((CORNER_W * 2 * 2 // 3, (H - CORNER_TOP) * 2 // 3), Image.LANCZOS).save(OUT + '/cadre-coins.png', optimize=True)

flat = Image.open(FLAT).convert('RGBA')
flat = np.asarray(flat).astype(np.float32)
flat = flat[..., :3] * (flat[..., 3:] / 255)
flat[240:3090, 2732:5036] = 0
yy, xx = np.mgrid[0:H, 0:W].astype(np.float32) + .5
CX, CY = SCREEN[0] + SCREEN[2] / 2, SCREEN[1] + SCREEN[3] / 2


def rounded(half_w, half_h, r):
    qx, qy = np.abs(xx - CX) - half_w + r, np.abs(yy - CY) - half_h + r
    return np.hypot(np.maximum(qx, 0), np.maximum(qy, 0)) + np.minimum(np.maximum(qx, qy), 0) - r


def depth(mask):
    return nd.distance_transform_edt(np.pad(mask, 1))[1:-1, 1:-1].astype(np.float32)


def dome(d, r):
    return r * np.sqrt(1 - (1 - np.clip(d / r, 0, 1)) ** 2)


# The same height as relief_shollow.py, so the light falls on the same shapes.
ink = flat.max(2) > 60
body = nd.binary_fill_holes(nd.binary_closing(ink, np.ones((9, 9))))
height = nd.gaussian_filter(dome(depth(body), 48), 4.4) * .8 + nd.gaussian_filter(dome(depth(ink), 26), 3) * .7
gy, gx = np.gradient(height)
del height
nz = 1 / np.sqrt(1 + gx * gx + gy * gy)
nx, ny = -gx * nz, -gy * nz
cover = nd.gaussian_filter(ink.astype(np.float32), 1)
# The dark red parts are gold in the shade: a light finds them again.
gold = np.maximum(flat / 255, np.array((.55, .36, .05), np.float32) * ink[..., None])
# Metal: half its own colour, half the light's.
gold = .5 * gold + .5 * gold.max(2, keepdims=True)

glass = rounded(SCREEN[2] / 2, SCREEN[3] / 2, 68)
rim = rounded(SCREEN[2] / 2 + WALL_X, SCREEN[3] / 2 + WALL_Y, 152)
wall = np.clip(.5 - rim, 0, 1) * np.clip(glass + .5, 0, 1)
near = np.clip(glass / np.maximum(glass - rim, 1e-3), 0, 1)
wy, wx = np.gradient(nd.gaussian_filter(glass, 4))
seen = np.clip(glass + .5, 0, 1)        # nothing on the game
inward = np.where(xx < CX, 1, -1).astype(np.float32)

for name, lx, ly, lz in (('cote', .86, 0, .42), ('bas', .12, .86, .42), ('haut', .30, -.80, .42)):
    lam = np.clip(nx * lx * inward + ny * ly + nz * lz - .22, 0, None) / .78
    shine = np.clip(lam, 0, 1) ** 9
    metal = gold * lam[..., None] * 1.05 + shine[..., None] * np.array((.9, .88, .84), np.float32)
    panel = np.full((H, W, 1), .036, np.float32) * np.array((1, .97, .95), np.float32)
    pic = panel * (1 - cover[..., None]) + metal * cover[..., None]
    # The recess's walls face the screen: which one depends on where the light is.
    facing = {'cote': np.abs(wx), 'bas': np.clip(-wy, 0, 1), 'haut': np.clip(wy, 0, 1)}[name]
    pic = pic * (1 - wall)[..., None] + (wall * (.07 + .24 * facing) * (1 - .62 * near))[..., None]
    pic = np.clip(pic * seen[..., None], 0, 1)
    small = np.dstack([np.asarray(Image.fromarray(pic[..., c]).resize(SMALL, Image.BOX)) for c in range(3)])
    Image.fromarray((np.clip(small, 0, 1) * 255 + .5).astype(np.uint8)).save(f'{OUT}/cadre-{name}.png', optimize=True)
