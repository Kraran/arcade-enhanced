#!/usr/bin/env python3
"""What Moon Cresta's 21:9 bezel needs to come alive (src/core/mooncrst_bezel.h): the
landscape without what is in front of it, the cockpit with its windows open and its
lights off, the pieces that move or light up (the two fighters, the levers, the keys,
the numbers, the lights), and what the light of the screen does to the cockpit.

    living_mooncrst.py bezel.png out_folder pieces.h

Writes dehors.png, cockpit.png, pieces.png and lumiere.png in out_folder
(artwork/mouncrst_hd) and the list of the pieces in pieces.h
(src/core/mooncrst_bezel_pieces.h). Needs numpy, scipy and Pillow.
"""
import os
import sys

import numpy as np
from PIL import Image, ImageDraw
from scipy import ndimage as nd
from scipy.spatial import ConvexHull

if len(sys.argv) != 4:
    sys.exit(__doc__)
SOURCE, OUT, LIST = sys.argv[1:4]
W, H = 2128, 912
MARGIN_X, MARGIN_TOP, OUTSIDE_HIGH = 56, 24, 680   # dehors.png: more than the windows show
OFF = 0.30                                         # a light that is off
SS = 4

art = np.asarray(Image.open(SOURCE).convert('RGB')).astype(np.float32)
assert art.shape == (H, W, 3), 'not the bezel this was made for'
r, g, b = art[..., 0], art[..., 1], art[..., 2]
high, low = art.max(2), art.min(2)
Y, X = np.mgrid[:H, :W]


def outline(points, dx=0.0, dy=0.0):
    """A polygon as a mask with soft edges, 0 to 1."""
    im = Image.new('L', (W * SS, H * SS))
    ImageDraw.Draw(im).polygon([((x + dx) * SS, (y + dy) * SS) for x, y in points], fill=255)
    return np.asarray(im.resize((W, H), Image.BOX)).astype(np.float32) / 255.0


def soft(mask, much=0.7):
    return np.clip(nd.gaussian_filter(mask.astype(np.float32), much), 0.0, 1.0)


# --- The windows: all that the grey of the cockpit and its black outline leave.
grey = (high - low < 34) & (high > 95) & (high < 205) & (b >= r - 6)
labels, count = nd.label(grey)
sizes = nd.sum(grey, labels, range(1, count + 1))
metal = nd.binary_opening(np.isin(labels, 1 + np.flatnonzero(sizes > 3000)), np.ones((3, 3)))
inside = (X >= 5) & (X < W - 5) & (Y >= 5)
free, _ = nd.label(~nd.binary_dilation(metal, iterations=2) & inside)
windows = np.zeros((H, W), bool)
for x, y in ((100, 60), (1060, 60), (2060, 300)):
    windows |= free == free[y, x]
near_metal = nd.distance_transform_edt(~nd.binary_fill_holes(metal | ~windows & inside))
windows &= near_metal > 4.0
labels, count = nd.label(windows)
sizes = nd.sum(windows, labels, range(1, count + 1))
windows = np.isin(labels, 1 + np.flatnonzero(sizes > 3000))

# --- The fighters, white with black lines, and their lasers.
FIGHTERS = [  # around it, its two guns, its middle
    ((795, 100, 1070, 275), [(808, 171), (855, 262)], (935, 163)),
    ((1085, 145, 1272, 258), [(1262, 184), (1099, 229)], (1176, 181)),
]
fighters, cores = [], []
for (x0, y0, x1, y1), _, _ in FIGHTERS:
    here = (X >= x0) & (X < x1) & (Y >= y0) & (Y < y1)
    white = here & (low > 150) & (high - low < 50)
    part, count = nd.label(white, np.ones((3, 3)))
    white = np.isin(part, 1 + np.flatnonzero(nd.sum(white, part, range(1, count + 1)) > 25))
    white = nd.binary_closing(white, iterations=5) & here
    part, count = nd.label(nd.binary_dilation(white, iterations=2))
    white &= part == 1 + int(np.argmax(nd.sum(white, part, range(1, count + 1))))
    body = nd.binary_fill_holes(white)
    # Its outline: that of a pen, as wide all around.
    cores.append(body)
    fighters.append(nd.distance_transform_edt(~body) < 3.2)
laser = (r > 185) & (g < 130) & (b < 75) & (r - g > 90) & windows
laser = nd.binary_dilation(nd.binary_opening(laser, np.ones((2, 2))), iterations=4)

# --- The landscape, whole: what was hidden is the mirror of what is beside it.
gone = laser.copy()
for body in fighters:
    gone |= nd.binary_dilation(body, iterations=7)
wide = np.zeros((MARGIN_TOP + OUTSIDE_HIGH, W + 2 * MARGIN_X), bool)
wide[MARGIN_TOP:, MARGIN_X:-MARGIN_X] = (windows & ~gone & (near_metal > 11.0) & (X > 6) & (X < W - 7) & (Y > 7))[:OUTSIDE_HIGH]
seen = np.zeros(wide.shape + (3,), np.float32)
seen[MARGIN_TOP:, MARGIN_X:-MARGIN_X] = art[:OUTSIDE_HIGH]
iy, ix = nd.distance_transform_edt(~wide, return_distances=False, return_indices=True)
yy, xx = np.mgrid[:wide.shape[0], :wide.shape[1]]
my, mx = np.clip(2 * iy - yy, 0, wide.shape[0] - 1), np.clip(2 * ix - xx, 0, wide.shape[1] - 1)
hit = wide[my, mx]
landscape = np.where(hit[..., None], seen[my, mx], seen[iy, ix])
landscape[wide] = seen[wide]
# Only sky behind the large fighter's body: the cloud's mirror made a mountain there.
sky = np.zeros(wide.shape, bool)
sky[MARGIN_TOP:MARGIN_TOP + 226, MARGIN_X:-MARGIN_X] = nd.binary_dilation(fighters[0], iterations=7)[:226]
landscape[sky] = np.median(art[60:100, 700:800].reshape(-1, 3), axis=0)

# --- The pieces of the dashboard, by their colours.
colours = {
    'Orange': (r > 190) & (g < 150) & (b < 70),
    'Yellow': (r > 200) & (g >= 150) & (b < 110),
    'Green': (g > r + 40) & (g > b + 40) & (g > 110),
    'Blue': (b > r + 50) & (b > 120),
}


def piece(colour, *boxes, but=None, over=3, lines=False):
    """The largest thing of that colour in each box, its inner lines too (`lines`: they part it)."""
    m = np.zeros((H, W), bool)
    for x0, y0, x1, y1 in boxes:
        part = colours[colour][y0:y1, x0:x1]
        if but is not None:
            part = part & ~but[y0:y1, x0:x1]
        if lines:
            part = nd.binary_closing(np.pad(part, 4), np.ones((3, 3)))[4:-4, 4:-4]
        each, n = nd.label(part)
        m[y0:y1, x0:x1] |= each == 1 + int(np.argmax(nd.sum(part, each, range(1, n + 1))))
    return nd.binary_fill_holes(nd.binary_closing(np.pad(m, 8), np.ones((3, 3)), iterations=over))[8:-8, 8:-8]


def hull(mask):
    points = np.argwhere(mask)
    around = points[ConvexHull(points).vertices]
    return outline([(x + 0.5, y + 0.5) for y, x in around]) > 0.5


O, Yl, G, B = 'Orange', 'Yellow', 'Green', 'Blue'
CELLS = [  # the numbers of the two missile banks, from left to right
    (B, (566, 527, 596, 581)), (B, (602, 513, 632, 566)), (B, (638, 499, 668, 550)), (O, (673, 487, 701, 535)), (O, (708, 475, 735, 521)),
    (B, (1391, 476, 1417, 523)), (B, (1422, 488, 1449, 537)), (B, (1454, 500, 1482, 551)), (B, (1486, 512, 1515, 565)), (B, (1520, 525, 1548, 579)),
]
LIGHTS = [
    (O, (502, 582, 518, 610)), (O, (459, 598, 474, 620)), (O, (463, 680, 474, 697)),
    (O, (85, 728, 105, 757)), (O, (59, 739, 79, 768)), (O, (31, 750, 52, 780)), (O, (85, 755, 105, 785)), (O, (59, 766, 79, 797)), (O, (31, 778, 52, 809)),
    (O, (94, 819, 119, 849)), (O, (94, 840, 119, 871)), (O, (41, 855, 64, 885)),
    (O, (492, 771, 498, 782)), (O, (475, 779, 482, 791)), (O, (491, 794, 497, 804)), (O, (491, 807, 498, 822)), (O, (476, 817, 482, 832)), (Yl, (506, 761, 514, 777)),
    (G, (256, 864, 273, 889)), (G, (229, 879, 248, 906)), (G, (256, 884, 273, 907)),
    (Yl, (1688, 593, 1700, 610)), (Yl, (1710, 600, 1723, 616)), (O, (1687, 636, 1699, 652)), (O, (1709, 643, 1722, 660)), (O, (1688, 673, 1700, 690)),
    (G, (1710, 681, 1724, 699)), (G, (1688, 696, 1700, 715)), (O, (1709, 705, 1722, 723)), (O, (1686, 726, 1698, 743)), (O, (1708, 736, 1721, 754)),
    (O, (1596, 679, 1608, 698)), (O, (1630, 694, 1644, 714)), (O, (1755, 614, 1766, 629)), (O, (1754, 652, 1767, 670)), (O, (1752, 738, 1784, 782)),
    (G, (1893, 709, 1913, 734)), (O, (1828, 738, 1842, 760)), (G, (1849, 748, 1861, 768)),
    (O, (1994, 726, 2012, 745)), (O, (2020, 737, 2042, 758)), (O, (2051, 749, 2073, 770)), (O, (2082, 761, 2102, 782)),
    (G, (1992, 761, 2013, 789)), (G, (2020, 773, 2042, 802)), (G, (2050, 786, 2073, 817)), (G, (2081, 800, 2105, 831)),
    (O, (1992, 788, 2013, 817)), (O, (2020, 800, 2042, 832)), (O, (2050, 814, 2073, 846)), (O, (2081, 829, 2105, 862)),
    (B, (1992, 826, 2010, 850)), (O, (2020, 840, 2038, 864)), (B, (2050, 855, 2068, 880)), (O, (2081, 870, 2101, 897)),
]
split = outline([(500, 480), (668.7, 546), (690.6, 575), (690.6, 590), (678, 600), (678, 640), (500, 640)]) > 0.5
NUMBERS = [piece(colour, box, over=7) for colour, box in CELLS]
numbers = nd.binary_dilation(np.any(NUMBERS, axis=0), iterations=2)
KEYS = [piece(O, (565, 579, 619, 635), but=numbers, lines=True), piece(O, (602, 564, 655, 618), but=numbers, lines=True), piece(O, (639, 534, 709, 602), but=numbers, lines=True) & split, piece(O, (639, 534, 712, 603), but=numbers, lines=True) & ~split, piece(O, (709, 519, 743, 587), but=numbers, lines=True),
        piece(O, (1375, 521, 1416, 553), (1364, 547, 1397, 570), but=numbers, lines=True), piece(O, (1408, 534, 1448, 568), (1399, 561, 1428, 585), but=numbers, lines=True), piece(O, (1440, 547, 1480, 583), (1432, 577, 1461, 601), but=numbers, lines=True),
        piece(O, (1473, 562, 1514, 599), (1466, 592, 1496, 617), but=numbers, lines=True), piece(O, (1508, 576, 1549, 615), (1499, 608, 1530, 633), but=numbers, lines=True)]
KEYS = [m if n in (2, 3) else hull(m) for n, m in enumerate(KEYS)]
LEVERS = [
    [(x / 2.5, 440 + y / 2.5) for x, y in [(1620, 795), (1680, 763), (1735, 786), (1850, 783), (1917, 810), (1917, 844), (1765, 960), (1750, 964), (1750, 977), (1715, 1017), (1690, 1020), (1650, 1018), (1530, 1072), (1501, 1060), (1498, 975), (1550, 900), (1528, 878), (1575, 818)]],
    [(1330 + x / 2.506, 440 + y / 2.506) for x, y in [(62, 866), (75, 858), (110, 843), (245, 856), (300, 830), (345, 856), (352, 876), (392, 903), (447, 975), (442, 1000), (472, 1045), (470, 1117), (440, 1122), (418, 1139), (390, 1134), (225, 1072), (213, 1022), (62, 902)]],
]
DIALS = [((221.0, 750.5), (97 / 2, 148 / 2), (170, 670, 272, 830)), ((371.0, 686.5), (76 / 2, 118 / 2), (325, 620, 412, 748)), ((1627.0, 627.0), (63 / 2.005, 97 / 2.005), (1594, 575, 1660, 676))]

cockpit = art.copy()
# The outline of the windows, black again where the sky was still in it.
cockpit[~windows & ~metal & (nd.distance_transform_edt(~windows) < 9.0) & (high - low > 24)] = 0.0
cockpit[~inside] = 0.0
alpha = 1.0 - soft(windows, 0.8)
# The game's opening, and nothing but its black.
hole, _ = nd.label((high < 40) & (X > 792) & (X < 1336) & (Y > 360) & (Y < 897))
hole = nd.binary_erosion(nd.binary_fill_holes(hole == hole[600, 1064]), iterations=2)
opening = nd.find_objects(hole.astype(int))[0]
alpha *= 1.0 - soft(hole, 0.6)

cuts = []


def keep(kind, colour, mask, turn=None):
    """A piece, cut out along its soft mask."""
    where = nd.find_objects((mask > 0.004).astype(int))[0]
    y0, x0 = max(where[0].start - 1, 0), max(where[1].start - 1, 0)
    y1, x1 = min(where[0].stop + 1, H), min(where[1].stop + 1, W)
    at = turn or ((x0 + x1) / 2, (y0 + y1) / 2)
    cuts.append((kind, colour, x0, y0, art[y0:y1, x0:x1], mask[y0:y1, x0:x1], at))


for (_, _, turn), body, core in zip(FIGHTERS, fighters, cores):
    m = soft(body)
    art[(m > 0) & (~core | (r - b > 40))] = 0.0  # no sky on its edge
    keep('Fighter', 'White', m, turn)
for points in LEVERS:
    m = outline(points)
    m *= 1.0 - soft(nd.binary_dilation(nd.binary_opening(grey & (m > 0), np.ones((2, 2)))))
    keep('Lever', 'Orange', m)
    # Behind it: the rails and the edges go straight down, the marks do not.
    held = nd.binary_dilation(m > 0, iterations=2)
    columns = np.flatnonzero(held.any(0))
    first = np.array([np.flatnonzero(held[:, x])[0] for x in columns])
    above = np.array([np.median(art[y - 22:y - 1, x], axis=0) for x, y in zip(columns, first)])
    line = above.max(1) < 100
    plain = np.median(above[~line], axis=0)
    for x, c, black in zip(columns, above, line):
        cockpit[held[:, x], x] = c if black else plain
for m in KEYS:
    keep('Key', 'Orange', soft(nd.binary_dilation(m)))
for (colour, _), number in zip(CELLS, NUMBERS):
    m = soft(nd.binary_dilation(hull(number)))
    keep('Cell', colour, m)
    cockpit *= (1.0 - (1.0 - OFF) * m)[..., None]
for colour, box in LIGHTS:
    m = soft(nd.binary_dilation(piece(colour, box, over=1)))
    keep('Light', colour, m)
    cockpit *= (1.0 - (1.0 - OFF) * m)[..., None]
# The needles are drawn by the application.
for (cx, cy), (rx, ry), (x0, y0, x1, y1) in DIALS:
    m = np.zeros((H, W), bool)
    m[y0:y1, x0:x1] = ((r > 90) & (g < 0.62 * r) & (b < 0.5 * r))[y0:y1, x0:x1]
    m &= ((X - cx) / rx) ** 2 + ((Y - cy) / ry) ** 2 < 0.86
    cockpit[nd.binary_dilation(m, iterations=2)] = 4.0

# --- The screen's light on the cockpit: on all of it a little, most on the edges
# turned to the screen.
dark = soft(cockpit.max(2) < 60, 0.8)
cx, cy = 1064.0, 630.0
dx, dy = cx - X, cy - Y
# From a side it comes level, from above and below straight.
out_x, out_y = np.maximum(np.abs(X - cx) - 262, 0), np.maximum(np.abs(Y - cy) - 262, 0)
dx, dy = np.sign(dx) * (out_x + 1), np.sign(dy) * (out_y + 1)
far = np.maximum(np.hypot(dx, dy), 1.0)
rim = np.zeros((H, W), np.float32)
for step in range(2, 7):
    at = nd.map_coordinates(dark, [Y + dy / far * step, X + dx / far * step], order=1, mode='nearest')
    rim = np.maximum(rim, at * (1.0 - (step - 2) / 6.0))
rim = nd.gaussian_filter(rim * (1.0 - dark), 0.7)
shine = cockpit * (0.42 + 0.95 * rim)[..., None] * alpha[..., None]

# --- The pieces side by side, the highest first.
ATLAS = 512
places, left, top, line = {}, 1, 1, 0
for n in sorted(range(len(cuts)), key=lambda n: -cuts[n][5].shape[0]):
    h, w = cuts[n][5].shape
    if left + w + 1 > ATLAS:
        left, top, line = 1, top + line + 2, 0
    places[n] = (left, top)
    left, line = left + w + 2, max(line, h)
pieces = np.zeros((top + line + 1, ATLAS, 4), np.float32)
entries = []
for n, (kind, colour, x, y, rgb, mask, at) in enumerate(cuts):
    (u, v), (h, w) = places[n], mask.shape
    pieces[v:v + h, u:u + w] = np.dstack([rgb, mask])
    entries.append(f'    {{{kind}, {colour}, {x}, {y}, {w}, {h}, {u}, {v}, {at[0]:.1f}f, {at[1]:.1f}f}},')

os.makedirs(OUT, exist_ok=True)


def save(name, rgb, a=None):
    q = np.clip(np.round(rgb), 0, 255).astype(np.uint8)
    if a is not None:
        a8 = np.clip(np.round(a * 255), 0, 255).astype(np.uint8)
        q = np.dstack([np.where((a8 > 0)[..., None], q, 0), a8]).astype(np.uint8)
    Image.fromarray(q).save(os.path.join(OUT, name), optimize=True)


save('dehors.png', landscape)
save('cockpit.png', cockpit, alpha)
save('pieces.png', pieces[..., :3], pieces[..., 3])
save('lumiere.png', shine)
with open(LIST, 'w', encoding='utf-8', newline='\n') as f:
    f.write('// Made by tools/living_mooncrst.py: the pieces of Moon Cresta\'s bezel, in its pixels:\n'
            '// what they are, their colour, their place, that in pieces.png, the point they turn about.\n'
            f'// The opening: {opening[1].start}, {opening[0].start} to {opening[1].stop}, {opening[0].stop}.\n')
    f.write('\n'.join(entries) + '\n')
print(len(entries), 'pieces, opening', opening)
