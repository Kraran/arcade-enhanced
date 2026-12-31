#!/usr/bin/env python3
"""Gives Frogger's flat 21:9 bezel some depth: the screen is at the bottom of a hole
cut in the road. Its walls are the road's own asphalt, darker and darker down to the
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
GLASS = (2280, 266, 3880, 2394)     # the bottom of the hole, a little more than the game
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
yy, xx = np.mgrid[y0:y1, x0:x1].astype(np.float32) + .5


def smooth(a, b, v):
    t = np.clip((v - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


# How near the rim (1) or the screen (0) each point is, and which wall it is on.
sides = np.stack([(GLASS[1] - yy) / (GLASS[1] - y0), (yy - GLASS[3]) / (y1 - GLASS[3]),
                  (GLASS[0] - xx) / (GLASS[0] - x0), (xx - GLASS[2]) / (x1 - GLASS[2])])
near, which = np.clip(sides.max(0), 0, 1), sides.argmax(0)
inside = sides.max(0) <= 0

# The asphalt goes down the walls, in perspective: closer together further down.
cx, cy = (x0 + x1) / 2, (y0 + y1) / 2
wide, high = (GLASS[2] - GLASS[0]) / (x1 - x0), (GLASS[3] - GLASS[1]) / (y1 - y0)
upright = which >= 2
along = np.where(upright, (yy - cy) / (high + (1 - high) * near) + cy, (xx - cx) / (wide + (1 - wide) * near) + cx - x0)
down = LONG * (1 - near) / (.55 + .45 * near) + which * 250
stone = nd.map_coordinates(grey, [STONES[1] + along, STONES[0] + down], order=1, mode='reflect') / 150

# Light from above and a little from the left: the lower wall catches it, the upper one
# is in the shade; all of them end in the dark, where the screen shines.
face = np.array([.30, .92, .44, .60], np.float32)[which]
wall = stone * 118 * face * (.07 + .93 * near ** 1.5)
# The shadow of the upper and left edges, thrown on the walls beside them.
wall *= 1 - .45 * np.exp(-np.maximum(yy - y0, 0) / 60) * upright * smooth(1.02, .5, near)
wall *= 1 - .35 * np.exp(-np.maximum(xx - x0, 0) / 60) * ~upright * smooth(1.02, .5, near)
# The cut edge of the road: a worn lip that catches the light, below and to the right.
edge = np.minimum(np.minimum(xx - x0, x1 - xx), np.minimum(yy - y0, y1 - yy))
wall += np.array([14, 78, 24, 52], np.float32)[which] * np.exp(-(edge / 3.5) ** 2) * np.clip(stone, .5, 1.3)

# A soft shadow of the walls round the screen: it ends before the game does begin.
deep = np.minimum(np.minimum(xx - GLASS[0], GLASS[2] - xx), np.minimum(yy - GLASS[1], GLASS[3] - yy))
veil = np.where(inside, .45 * np.clip(1 - deep / 7, 0, 1) ** 2, 1)

part = big[y0:y1, x0:x1]
for c, tint in enumerate((.97, .99, 1.04)):
    part[..., c] = np.where(inside, 0, np.clip(wall * tint + .5, 0, 255))
part[..., 3] = np.clip(veil * 255 + .5, 0, 255)

Image.fromarray(big).save(sys.argv[2], optimize=True)
