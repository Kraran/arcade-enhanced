#!/usr/bin/env python3
"""Gives Frogger's flat 21:9 bezel some depth: the screen is at the bottom of a hole
cut in the road, with round corners. Its walls are the road's own asphalt, darker and darker down to the
screen. The drawing around it does not change.

    relief_frogger.py flat_bezel.png frogger_bezel_21x9.png

Run it on Franck's flat drawing (frogger_bezel_21x9.png before this tool was added, in
the repository's history), never on its own result. artwork/frogger/default.lay places
the game in it, at 94 % of its old size: the drawing leaves no room for walls outside
the opening, between the rules and the tyre's track. Needs numpy, scipy and Pillow.
"""
import sys
import numpy as np
from PIL import Image
from scipy import ndimage as nd

if len(sys.argv) != 3:
    sys.exit(__doc__)
FULL = (6123, 2624)
RIM = (2205, 182, 3955, 2479)       # the drawing's opening: left, top, right, bottom
GLASS = (2276, 262, 3884, 2398)     # the bottom of the hole: its round corners clear the game's
ROUND = (46, 122)                   # the corners' radius, at the bottom and at the rim
MOVE = 126                          # from where the road is taken for the rim's corners
STONES = (4900, 0)                  # there and to the right, nothing but asphalt
LONG = 170                          # how deep the walls are, in the asphalt's own pixels

flat = Image.open(sys.argv[1]).convert('RGBA')
if flat.size != FULL:
    sys.exit(f'{sys.argv[1]}: expected {FULL[0]} x {FULL[1]}, got {flat.size[0]} x {flat.size[1]}')
big = np.array(flat)
if big[1330, 3080, 3]:
    sys.exit('this drawing has its walls already, or no opening')
grey = big[..., :3].mean(2).astype(np.float32)

x0, y0, x1, y1 = RIM
# The road goes on into the round corners of the hole, and over its old black outline.
road = np.empty((y1 - y0 + 6, x1 - x0 + 6, 3), big.dtype)
half = (y1 - y0) // 2
road[:half] = big[y0 - 3 - MOVE:y0 - 3 - MOVE + half, x0 - 3:x1 + 3, :3]
road[half:] = big[y1 + 3 + MOVE - (len(road) - half):y1 + 3 + MOVE, x0 - 3:x1 + 3, :3]
road[:, :3] = big[y0 - 3:y1 + 3, x0 - 9:x0 - 6, :3]
road[:, -3:] = big[y0 - 3:y1 + 3, x1 + 6:x1 + 9, :3]
x0, y0, x1, y1 = x0 - 3, y0 - 3, x1 + 3, y1 + 3         # what is drawn again
yy, xx = np.mgrid[y0:y1, x0:x1].astype(np.float32) + .5


def smooth(a, b, v):
    t = np.clip((v - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def outside(box, r):
    """Signed distance to a rectangle with round corners, negative inside."""
    qx = np.abs(xx - (box[0] + box[2]) / 2) - (box[2] - box[0]) / 2 + r
    qy = np.abs(yy - (box[1] + box[3]) / 2) - (box[3] - box[1]) / 2 + r
    return np.hypot(np.maximum(qx, 0), np.maximum(qy, 0)) + np.minimum(np.maximum(qx, qy), 0) - r


glass, rim = outside(GLASS, ROUND[0]), outside(RIM, ROUND[1])
near = np.clip(glass / np.maximum(glass - rim, 1e-3), 0, 1)     # the screen 0, the rim 1
# Where each point looks: straight out of its side, turning round in the corners.
cx, cy, r = (RIM[0] + RIM[2]) / 2, (RIM[1] + RIM[3]) / 2, ROUND[1]
a, b = (RIM[2] - RIM[0]) / 2, (RIM[3] - RIM[1]) / 2
dx, dy = np.abs(xx - cx) - (a - r), np.abs(yy - cy) - (b - r)
corner = (dx > 0) & (dy > 0)
upright = dx > dy                   # on the left or on the right
turn = np.where(corner, np.arctan2(np.maximum(dx, 0), np.maximum(dy, 1e-3)), np.where(upright, np.pi / 2, 0))
nx, ny = np.sin(turn) * np.sign(xx - cx), np.cos(turn) * np.sign(yy - cy)

# The asphalt goes down the walls, in perspective: closer together further down.
along = np.where(corner, r * turn, np.where(upright, r * np.pi / 2 - dy, dx))      # round a quarter of the hole
down = LONG * (1 - near) / (.55 + .45 * near) + (xx > cx) * 250 + (yy > cy) * 500
stone = nd.map_coordinates(grey, [STONES[1] + 1100 + along, STONES[0] + down], order=1, mode='reflect') / 150

# Light from above and a little from the left: the lower wall catches it, the upper one
# is in the shade; all of them end in the dark, where the screen shines.
def lit(top, foot, left, right):
    return ny * ny * np.where(ny > 0, foot, top) + nx * nx * np.where(nx > 0, right, left)


wall = stone * 118 * lit(.30, .92, .44, .60) * (.07 + .93 * near ** 1.5)
# The shadow of the upper and left edges, thrown on the walls beside them.
wall *= 1 - .45 * np.exp(-np.maximum(yy - RIM[1], 0) / 60) * nx * nx * smooth(1.02, .5, near)
wall *= 1 - .35 * np.exp(-np.maximum(xx - RIM[0], 0) / 60) * ny * ny * smooth(1.02, .5, near)
# The cut edge of the road: a worn lip that catches the light, below and to the right.
wall += lit(14, 78, 24, 52) * np.exp(-(rim / 3.5) ** 2) * np.clip(stone, .5, 1.3)

# A soft shadow of the walls round the screen: it ends before the game does begin.
veil = .45 * np.clip(1 + glass / 7, 0, 1) ** 2
pane, open_ = np.clip(.5 - glass, 0, 1), np.clip(.5 - rim, 0, 1)       # smooth lines
alpha = 1 - pane * (1 - veil)
line = 1 - .75 * np.clip(2 - np.abs(rim), 0, 1)      # the drawing's own outline, thin and dark
part = big[y0:y1, x0:x1]
for c, tint in enumerate((.97, .99, 1.04)):
    lum = road[..., c] * (1 - open_) + np.clip(wall * tint, 0, 255) * open_ * (1 - pane)
    part[..., c] = np.clip(lum * line / np.maximum(alpha, 1e-3) + .5, 0, 255)
part[..., 3] = np.clip(alpha * 255 + .5, 0, 255)

Image.fromarray(big).save(sys.argv[2], optimize=True)
