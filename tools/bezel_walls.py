#!/usr/bin/env python3
"""The walls of the recess that the 21:9 bezels have around the game, for the
reflections on them (src/core/bezel_walls.h): white where a wall is, black
elsewhere and where something of the drawing passes in front of it.

    bezel_walls.py game [flat_bezel.png]

Reads the game's shapes in src/core/bezel_walls.cpp and its bezel in artwork/,
writes artwork/<game>_hd/cadre-parois.png. What stands before the walls is told by
its colour; with the flat drawing, the one its relief_*.py works on (Berzerk, Donkey
Kong: in the repository's history), by the drawing's opening. Scramble's picture is
made by living_scramble.py. Needs numpy, scipy and Pillow.
"""
import os
import re
import sys
import numpy as np
from PIL import Image
from scipy import ndimage as nd

GAMES = {'berzerk': 'berzerkf/berzerk_bezel_21x9.png', 'dkong': 'dkong/dkong_bezel_21x9.png',
         'frogger': 'frogger/frogger_bezel_21x9.png',
         'galaga': 'galaga/galaga_bezel_21x9.png', 'galaxian': 'galaxian/galaxian_bezel_wide.png',
         'gorf': 'gorf/gorf_bezel_21x9.png', 'phoenix': 'phoenix/phoenix219.png',
         'shollow': 'shollow/shollow_bezel_21x9.png', 'spiders': 'spiders/spiders_bezel_21x9.png',
         'llander': 'llander/llander_bezel_21x9.png', 'mouncrst': 'mouncrst/MoonCresta-21x9.png'}
if len(sys.argv) not in (2, 3) or sys.argv[1] not in GAMES:
    sys.exit(__doc__ + '\ngames: ' + ', '.join(GAMES))
GAME = sys.argv[1]
ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')
Image.MAX_IMAGE_PIXELS = None

code = open(os.path.join(ROOT, 'src/core/bezel_walls.cpp')).read()
entry = re.search(r'"%s_hd", ([^{]*)\{([^}]*)\}, \{([^}]*)\}' % GAME, code)
head, floor, rim = ([float(v.rstrip('f')) for v in re.findall(r'[-\d.]+f?', g)] for g in entry.groups())
FULL = (int(head[0]), int(head[1]))
K = max(1, round(FULL[0] / 2700))                       # light is soft: a part of the size will do
W, H = FULL[0] // K, FULL[1] // K
yy, xx = (np.mgrid[0:H, 0:W].astype(np.float32) + .5) * np.array((FULL[1] / H, FULL[0] / W), np.float32)[:, None, None]


def smooth(a, b, v):
    t = np.clip((v - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def outside(line):
    """Signed distance to a line around the screen, negative inside."""
    lt, lf, rt, rf, top, foot, r, bow_x, bow_y = line
    down = np.clip((yy - top) / (foot - top), 0, 1)
    left, right = lt + (lf - lt) * down, rt + (rf - rt) * down
    cx, a, b = (left + right) / 2, (right - left) / 2, (foot - top) / 2
    u, v = np.clip((xx - cx) / a, -1, 1), np.clip((yy - (top + foot) / 2) / b, -1, 1)
    qx, qy = np.abs(xx - cx) - (a - r) + bow_x * v * v, np.abs(yy - (top + foot) / 2) - (b - r) + bow_y * u * u
    return np.hypot(np.maximum(qx, 0), np.maximum(qy, 0)) + np.minimum(np.maximum(qx, qy), 0) - r


inner, outer = outside(floor), outside(rim)
near = np.clip(inner / np.maximum(inner - outer, 1e-3), 0, 1)
walls = np.clip(.5 + inner / K, 0, 1) * np.clip(.5 - outer / K, 0, 1) * (1 - .6 * smooth(.80, 1, near))

pic = Image.open(os.path.join(ROOT, 'artwork', GAMES[GAME])).convert('RGBA')
assert pic.size == FULL, f'{GAMES[GAME]}: expected {FULL}, got {pic.size}'
pic = np.asarray(pic.resize((W, H), Image.BOX)).astype(np.float32)
if len(sys.argv) == 3:
    flat = Image.open(sys.argv[2]).convert('RGBA')
    assert flat.size == FULL, f'{sys.argv[2]}: expected {FULL}, got {flat.size}'
    walls *= 1 - np.asarray(flat.getchannel('A').resize((W, H), Image.BOX)).astype(np.float32) / 255
elif GAME != 'mouncrst':                                # its walls are drawn: black, then a grey edge
    light = pic[..., :3] * pic[..., 3:] / 255
    thing = (light.max(2) - light.min(2) > 26) | (light.max(2) > 175)
    thing = nd.binary_opening(nd.binary_closing(thing, iterations=3), iterations=1)
    walls *= 1 - nd.gaussian_filter(nd.binary_dilation(thing, iterations=2).astype(np.float32), .8)
out = os.path.join(ROOT, 'artwork', GAME + '_hd')
os.makedirs(out, exist_ok=True)
Image.fromarray((np.clip(walls, 0, 1) * 255 + .5).astype(np.uint8)).convert('RGB').save(os.path.join(out, 'cadre-parois.png'), optimize=True)
