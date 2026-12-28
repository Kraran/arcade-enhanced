#!/usr/bin/env python3
"""Gives Spiders' flat 21:9 bezel some depth: its panels, drawn in perspective, become
a real corridor. They come out in relief and get darker towards the screen, which is
a slightly bulging glass at the bottom of a black recess. The strips at the sides
keep their full colours, as a front before the corridor.

    relief_spiders.py flat_bezel.png spiders_bezel_21x9.png

Run it on the flat drawing (spiders_bezel_21x9.png before this tool was added, in the
repository's history), never on its own result. artwork/spiders/default.lay places the
game in it, at 96 % of its old size. Needs numpy, scipy and Pillow.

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
FULL = (8684, 3722)
W, H = 4342, 1861                   # working size: all the lengths below are in its pixels
CX, CY = 2175.0, 1036.0             # the game's centre
GAME = (965.0, 1287.0)              # its size, in default.lay too (there at full size)
# The game writes on its very first and last lines: the glass goes past the picture, so
# that its curved sides and round corners hide nothing.
BOW, CORNER = 24.0, 48.0
GLASS = (CX - GAME[0] / 2 - BOW, CY - GAME[1] / 2 - 18, CX + GAME[0] / 2 + BOW, CY + GAME[1] / 2 + 18)
HOLE = (CX - 552, 333.0, CX + 552, 1739.0)      # the recess, just inside the panels
CORRIDOR = (1256.0, 56.0, 3086.0, 1823.0)       # the outer edges of the cabinet's own drawing
FRONT = (1231, 3111)                            # beyond these columns, the added strips
BEVEL = 17.0

flat = Image.open(BEZEL).convert('RGBA')
if flat.size != FULL:
    sys.exit(f'{BEZEL}: expected {FULL[0]} x {FULL[1]}, got {flat.size[0]} x {flat.size[1]}')
half = np.asarray(flat.resize((W, H), Image.BOX)).astype(np.float32)
art = half[..., :3] * half[..., 3:] / 255
yy, xx = np.mgrid[0:H, 0:W].astype(np.float32) + .5


def smooth(a, b, v):
    t = np.clip((v - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def tube(box, r, bow_x, bow_y):
    """Signed distance (negative inside) to a rectangle with round corners, its sides bulging."""
    cx, cy = (box[0] + box[2]) / 2, (box[1] + box[3]) / 2
    a, b = (box[2] - box[0]) / 2, (box[3] - box[1]) / 2
    u, v = np.clip((xx - cx) / a, -1, 1), np.clip((yy - cy) / b, -1, 1)
    qx = np.abs(xx - cx) - (a - r) + bow_x * v * v
    qy = np.abs(yy - cy) - (b - r) + bow_y * u * u
    return np.hypot(np.maximum(qx, 0), np.maximum(qy, 0)) + np.minimum(np.maximum(qx, qy), 0) - r


glass, rim = tube(GLASS, CORNER, BOW, 8), tube(HOLE, 96, BOW, 8)

# --- The panels: round lit edges, and the thickness seen below and to their right ---
panel = (art.max(2) > 60) & (half[..., 3] > 252) & (rim > 0)
cover = np.clip(art.max(2) / 127, 0, 1) * panel
depth = nd.distance_transform_edt(panel).astype(np.float32)
t = np.clip(depth / BEVEL, 0, 1)
gy, gx = np.gradient(nd.gaussian_filter(BEVEL * .8 * np.sqrt(1 - (1 - t) ** 2), 2.4))
lit = np.clip((.40 * gx + .62 * gy + .68) / np.sqrt(1 + gx * gx + gy * gy), 0, 1)
gain = (.30 + 1.02 * lit) * (1.04 - .12 * yy / H)
add = lit ** 14 * smooth(1.5, 5, depth) * (1 - smooth(BEVEL * .7, BEVEL, depth)) * 95 * cover
side = np.zeros((H, W), np.float32)
side[7:, 4:] = cover[:-7, :-4]
add += np.clip(side - cover, 0, 1) * 26 * (.55 + .45 * smooth(0, 46, rim))

# --- The corridor: 0 at its entrance, 1 at the recess; the ceiling in the shade, the floor lit ---
x0, y0, x1, y1 = CORRIDOR
walls = np.stack([(xx - x0) / (HOLE[0] - x0), (x1 - xx) / (x1 - HOLE[2]),
                  (yy - y0) / (HOLE[1] - y0), (y1 - yy) / (y1 - HOLE[3])])
face = np.array([1.0, 1.0, .84, 1.15], np.float32)[np.argmin(walls, 0)]
fall = 1 - .60 * smooth(0, 1.05, np.clip(walls.min(0), 0, 1)) ** .8
light = np.where((xx > FRONT[0]) & (xx < FRONT[1]), face * fall, 1.04)
gain, add = gain * light, add * light

# --- The recess: from the glass (near 0) to the panels (near 1) ---
gy, gx = np.gradient(nd.gaussian_filter(glass, 1.5))
ln = np.maximum(np.hypot(gx, gy), 1e-3)
nx, ny = gx / ln, gy / ln
near = np.clip(glass / np.maximum(glass - rim, 1e-3), 0, 1)
# The bottom wall catches the light from above, the top one is in the shadow.
wall = 4 + (60 + 34 * ny + 26 * np.maximum(ny, 0) + 6 * nx) * near ** 1.35
wall *= 1 - .3 * np.exp(-((near - 1) / .06) ** 2)
lip = np.clip(1 + glass / 16, 0, 1) ** 2 * (.30 + .30 * np.maximum(-ny, 0))   # shadow on the picture
lip = np.minimum(lip, .48)          # under a half: the program takes more for the bezel itself
shine = np.exp(-(((xx - CX + .5 * (yy - 560)) / 300) ** 2 + ((yy - 520) / 150) ** 2)) * 7


# --- The full picture ---
def enlarge(a):
    return np.asarray(Image.fromarray(a.astype(np.float32)).resize(FULL, Image.BILINEAR))


big = np.asarray(flat)
hole = np.clip(.5 - 2 * enlarge(rim), 0, 1)
pane = np.clip(.5 - 2 * enlarge(glass), 0, 1)
G = enlarge(gain) * big[..., 3] / 255 * (1 - hole)
D, B = enlarge(add) * (1 - hole), enlarge(wall) * hole * (1 - pane)
S = enlarge(shine) * hole * pane
alpha = 1 - hole * pane * (1 - np.maximum(enlarge(lip), S / 255))
planes = []
for c, tint in enumerate((.95, .98, 1.05)):         # walls of a slightly cold black
    lum = np.clip(big[..., c] * G + D, 0, 255) + B * tint + S
    planes.append(Image.fromarray(np.clip(lum / np.maximum(alpha, 1e-3) + .5, 0, 255).astype(np.uint8)))
planes.append(Image.fromarray(np.clip(alpha * 255 + .5, 0, 255).astype(np.uint8)))
Image.merge('RGBA', planes).save(OUT)
