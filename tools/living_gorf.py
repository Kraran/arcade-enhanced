#!/usr/bin/env python3
"""What Gorf's 21:9 bezel needs to come alive (src/core/gorf_panel.h): what the
light of the screen does to the dashboard's reliefs, from the side, from below and
from above, the dashboard with every key, light and gauge lit from behind, and the
list of those.

    living_gorf.py flat_bezel.png out_folder pieces.h

The first is the flat drawing relief_gorf.py works on. Writes
tableau-{cote,bas,haut,allume}.png in out_folder (artwork/gorf_hd) and the list in
pieces.h (src/core/gorf_panel_pieces.h). Needs numpy, scipy and Pillow.
"""
import sys
import numpy as np
from PIL import Image
from scipy import ndimage as nd

if len(sys.argv) != 4:
    sys.exit(__doc__)
FLAT, OUT, LIST = sys.argv[1:4]
FULL = (8000, 3429)
W, H = 4000, 1715                   # working size, as in relief_gorf.py: all the lengths below are in its pixels
SMALL = (2667, 1143)                # a third: light is soft
CX, CY = 1999.25, 890.0
GAME, HOLE, CORNER, BOW = (976.0, 1301.0), (1088.0, 1378.0), 120.0, 26.0
OLD, NOTICE = (1445, 196, 2553, 1581), (2215, 1579, 2520, 1594)
BOARD = (2570, 940, 2960, 1580)     # around the Space Rank cards: the game lights those
KEY = 9.0

flat = Image.open(FLAT).convert('RGBA')
if flat.size != FULL:
    sys.exit(f'{FLAT}: expected {FULL[0]} x {FULL[1]}, got {flat.size[0]} x {flat.size[1]}')
half = np.asarray(flat.resize((W, H), Image.LANCZOS)).astype(np.float32)
art = half[..., :3] * half[..., 3:] / 255
for x0, y0, x1, y1 in (OLD, NOTICE):
    art[y0:y1, x0:x1] = 0
yy, xx = np.mgrid[0:H, 0:W].astype(np.float32) + .5
ink = art.max(2) > 60
white = art.min(2) > 200


def tube(size, r, bow):
    a, b = size[0] / 2, size[1] / 2
    u, v = np.clip((xx - CX) / a, -1, 1), np.clip((yy - CY) / b, -1, 1)
    qx = np.abs(xx - CX) - (a - r) + bow * v * v
    qy = np.abs(yy - CY) - (b - r) + bow * u * u
    return np.hypot(np.maximum(qx, 0), np.maximum(qy, 0)) + np.minimum(np.maximum(qx, qy), 0) - r


# --- The gauges and the raised plates, the same shapes as in relief_gorf.py ---
pieces = nd.label(nd.binary_closing(np.pad(ink, 8), np.ones((7, 7)))[8:-8, 8:-8])[0]
boxes = [(i, s, s[0].stop - s[0].start, s[1].stop - s[1].start) for i, s in enumerate(nd.find_objects(pieces), 1)]
height = np.zeros((H, W), np.float32)
gauges = []
crosses = []
for i, s, h, w in boxes:
    if h < 5 or w < 5:
        continue
    b = white[s]
    ring = np.concatenate([b[2:4, 6:-6].ravel(), b[-4:-2, 6:-6].ravel(), b[6:-6, 2:4].ravel(), b[6:-6, -4:-2].ravel()])
    bevelled = ring.size and ring.mean() > .8
    inside = pieces[s] == i
    grey = art[s][ink[s]].std(1).mean() < 4
    if 90 <= h <= 135 and 90 <= w <= 135 and abs(h - w) < 8 and grey and not bevelled:
        gauges.append((s[1].start, s[0].start, w, h))
        continue
    r = KEY if bevelled and inside.mean() > .93 else min(7.0, h / 5)
    t = np.clip(nd.distance_transform_edt(np.pad(inside & (ink[s] | bool(bevelled)), 1))[1:-1, 1:-1] / r, 0, 1)
    height[s] = np.maximum(height[s], t * r if r == KEY else r * np.sqrt(1 - (1 - t) ** 2))
    if 255 <= h <= 275 and 255 <= w <= 275:
        crosses += [(s[1].start + ox, s[0].start + oy, 114, 115) for ox in (3, 144) for oy in (0, 145)]
gauges += [c for c in crosses if not any(abs(c[0] - g[0]) < 9 and abs(c[1] - g[1]) < 9 for g in gauges)]
dial = np.zeros((H, W), np.float32)  # 1 in the gauges' glass
for x, y, w, h in gauges:
    d = np.hypot((xx - x - w / 2) / (w / 2), (yy - y - h / 2) / (h / 2))
    height = np.where(d < 1, 16 * np.sqrt(np.clip(1 - .8 * d * d, 0, 1)), height)
    dial = np.maximum(dial, np.clip((.90 - d) * w / 2, 0, 1))

# --- What the light of the screen does ---
gy, gx = np.gradient(nd.gaussian_filter(height, .8))
nz = 1 / np.sqrt(1 + gx * gx + gy * gy)
nx, ny = -gx * nz, -gy * nz
paint = art / 255
screen, rim = tube(GAME, CORNER, BOW), tube(HOLE, CORNER + 30, BOW * .8)
hole = np.clip(.5 - rim, 0, 1)
near = np.clip(screen / np.maximum(screen - rim, 1e-3), 0, 1)
wy, wx = np.gradient(nd.gaussian_filter(screen, 1.5))
seen = np.clip(screen + .5, 0, 1)   # nothing on the game
inward = np.where(xx < CX, 1, -1).astype(np.float32)


def write(pic, name):
    small = np.dstack([np.asarray(Image.fromarray(pic[..., c].astype(np.float32)).resize(SMALL, Image.BOX)) for c in range(3)])
    Image.fromarray((np.clip(small, 0, 1) * 255 + .5).astype(np.uint8)).save(f'{OUT}/tableau-{name}.png', optimize=True)


for name, lx, ly, lz in (('cote', .86, 0, .42), ('bas', .12, .86, .42), ('haut', .30, -.80, .42)):
    lam = np.clip(nx * lx * inward + ny * ly + nz * lz - .16, 0, None) / .84
    shine = np.clip(lam, 0, 1) ** 7
    glint = shine * np.where(dial > 0, .55, .75) * (ink | (dial > 0))
    # Plastic: its own colour, then the light's where it shines.
    pic = paint * lam[..., None] * 1.25 + glint[..., None] * np.array((.9, .92, .95), np.float32)
    pic = np.maximum(pic, .030) + (dial * .05)[..., None]
    facing = {'cote': np.abs(wx), 'bas': np.clip(-wy, 0, 1), 'haut': np.clip(wy, 0, 1)}[name]
    wall = (.07 + .30 * facing) * (1 - .55 * near)
    pic = pic * (1 - hole)[..., None] + (hole * wall)[..., None]
    write(pic * seen[..., None], name)

# --- Lit from behind ---
glow = np.zeros((H, W, 3), np.float32)
KINDS = ('Key', 'Bar', 'Led', 'Gauge', 'Ship')
COLOURS = {'Red': (1, .10, .06), 'Yellow': (1, .74, .06), 'Blue': (.06, .42, 1), 'White': (.86, .92, 1), 'Grey': (.95, .80, .55)}
LINES = np.array((.30, .88, 1), np.float32)
found = []


def within(s, box):
    return s[1].start >= box[0] and s[1].stop <= box[2] and s[0].start >= box[1] and s[0].stop <= box[3]


def in_gauge(x, y):
    return any(gx0 - 4 <= x <= gx0 + w + 4 and gy0 - 4 <= y <= gy0 + h + 4 for gx0, gy0, w, h in gauges)


frames = [s for i, s, h, w in boxes if 20 < h < 175 and 20 < w < 200 and (pieces[s] == i).mean() > .93]


def bevel(x, y, w, h):
    """A side of a key's white frame, not the key."""
    return any(f[1].start - 2 <= x and x + w <= f[1].stop + 2 and f[0].start - 2 <= y and y + h <= f[0].stop + 2 for f in frames)


solid = art.max(2) > 100
r, g, b = art[..., 0], art[..., 1], art[..., 2]
pale = art.max(2) - art.min(2) < 30
hues = {'White': pale & (g > 190), 'Grey': pale & (g <= 190), 'Blue': ~pale & (b > r),
        'Yellow': ~pale & (b <= r) & (g > r * .5), 'Red': ~pale & (b <= r) & (g <= r * .5)}
for colour, where in hues.items():
    # Across the letters cut in a strip, not from a light to the next.
    parts = nd.label(nd.binary_closing(np.pad(solid & where, 8), np.ones((1, 1 if colour in ('White', 'Grey') else 7)))[8:-8, 8:-8])[0]
    for i, s in enumerate(nd.find_objects(parts), 1):
        h, w = s[0].stop - s[0].start, s[1].stop - s[1].start
        x, y = s[1].start, s[0].start
        if h < 5 or w < 5 or within(s, BOARD) or in_gauge(x + w / 2, y + h / 2):
            continue
        fill = (parts[s] == i).mean()
        if fill < (.85 if colour in ('White', 'Grey') else .6) or (colour == 'Grey' and min(w, h) <= 18):
            continue
        if colour == 'White' and min(w, h) < 18 and bevel(x, y, w, h):
            continue
        kind = 'Led' if max(w, h) < 26 else 'Bar' if min(w, h) < 18 else 'Key'
        v, u = np.mgrid[0:h, 0:w].astype(np.float32) + .5
        d = np.maximum(np.abs(u / w - .5), np.abs(v / h - .5)) * 2
        lit = (1.0 - .45 * d ** 2)[..., None] * np.array(COLOURS[colour], np.float32)
        lit += (np.clip(1 - np.hypot(u / w - .5, v / h - .5) / .42, 0, 1) ** 1.5 * .28)[..., None]
        glow[s] = np.maximum(glow[s], lit * (solid & where)[s][..., None])
        found.append((x, y, w, h, kind, colour))
# The fighters' outlines: thin grey lines, alone.
drawn = nd.label(nd.binary_closing(np.pad(ink & hues['Grey'], 8), np.ones((5, 5)))[8:-8, 8:-8])[0]
for i, s in enumerate(nd.find_objects(drawn), 1):
    h, w = s[0].stop - s[0].start, s[1].stop - s[1].start
    x, y = s[1].start, s[0].start
    on_key = any(k[4] == 'Key' and k[0] < x + w and x < k[0] + k[2] and k[1] < y + h and y < k[1] + k[3] for k in found)
    if y > 1000 and 90 <= w <= 150 and 60 <= h <= 135 and not on_key and not in_gauge(x + w / 2, y + h / 2) and not within(s, BOARD):
        glow[s] = np.maximum(glow[s], (np.clip(art[s].max(2) / 140, 0, 1) * (drawn[s] == i))[..., None] * LINES)
        found.append((x, y, w, h, 'Ship', 'White'))
halo = np.dstack([nd.gaussian_filter(glow[..., c], 5) for c in range(3)])
for x, y, w, h in gauges:
    s = np.s_[max(y, 0):y + h, max(x, 0):x + w]
    d = np.hypot((xx[s] - x - w / 2) / (w / 2), (yy[s] - y - h / 2) / (h / 2))
    lines = np.clip(art[s].max(2) / 140, 0, 1) * (d < 1)
    glow[s] = (lines * .85 + np.clip(1 - d * d, 0, 1) * .16)[..., None] * LINES
    halo[s] = 0
    found.append((x, y, w, h, 'Gauge', 'White'))
write(np.maximum(glow, halo * .55) * np.clip(rim, 0, 1)[..., None], 'allume')

found.sort(key=lambda p: (KINDS.index(p[4]), p[0], p[1]))
with open(LIST, 'w', encoding='utf-8', newline='\n') as f:
    f.write('// Made by tools/living_gorf.py: the keys, lights and gauges of the dashboard.\n'
            '// x, y, width, height in the bezel\'s units, kind, colour.\n')
    f.writelines(f'{{{2 * x}, {2 * y}, {2 * w}, {2 * h}, {k}, {c}}},\n' for x, y, w, h, k, c in found)
print({k: sum(p[4] == k for p in found) for k in KINDS})
