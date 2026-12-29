#!/usr/bin/env python3
"""What Donkey Kong's 21:9 bezel needs to come alive (src/core/dkong_bezel.h): its
characters, barrels, hammers, flames, hearts and loads cut out one by one, what is
behind each of them, and what the light of the screen does to the bezel's reliefs,
from the side, from below and from above.

    living_dkong.py flat_bezel.png out_folder pieces.h

The first is the flat drawing relief_dkong.py works on; that script does the relief
here too, with the pieces and without them: what differs is a piece and its shadow.
Writes cadre-{pieces,fond,cote,bas,haut}.png in out_folder (artwork/dkong_hd) and the list
in pieces.h (src/core/dkong_bezel_pieces.h). Needs numpy, scipy and Pillow.
"""
import os
import runpy
import subprocess
import sys
import tempfile
import numpy as np
from PIL import Image, ImageDraw
from scipy import ndimage as nd

if len(sys.argv) != 4:
    sys.exit(__doc__)
FLAT, OUT, LIST = sys.argv[1:4]
FULL = (8000, 3429)
W, H = 4000, 1715                   # the pieces are kept at half size
SMALL = (2667, 1143)                # light is soft: a third
ATLAS = 2048
SHADOW = 64                         # how far a piece's shadow goes, in the bezel's units


def box(x0, y0, x1, y1):
    return [(x0, y0), (x1, y0), (x1, y1), (x0, y1)]


# The pieces, in the bezel's units: kind, the point it turns about, an outline drawn
# loosely around it. A later one lies over the earlier ones.
PIECES = [
    # The scaffolds: flames, down to the rim of their drum.
    ('Flame', (205, 1262), [(100, 1050), (247, 1050), (247, 1140), (270, 1150), (283, 1170), (283, 1205), (274, 1236), (240, 1247), (120, 1269), (100, 1262)]),
    ('Flame', (1840, 2030), [(1745, 1825), (1935, 1825), (1935, 2000), (1908, 2042), (1890, 2039), (1780, 2005), (1745, 1990)]),
    ('Flame', (6675, 1250), [(6570, 1005), (6790, 1005), (6790, 1240), (6728, 1262), (6602, 1231), (6570, 1210)]),
    ('Flame', (7232, 2846), [(7145, 2660), (7303, 2660), (7303, 2800), (7288, 2829), (7270, 2833), (7175, 2853), (7145, 2845)]),
    ('Barrel', (640, 570), [(492, 400), (530, 345), (590, 305), (670, 305), (780, 400), (780, 530), (715, 572), (650, 586), (590, 575), (495, 490)]),
    ('Barrel', (680, 1525), [(536, 1350), (600, 1268), (700, 1268), (818, 1370), (818, 1450), (770, 1520), (700, 1537), (640, 1530), (536, 1440)]),
    ('Barrel', (285, 2990), [(127, 2850), (165, 2785), (215, 2750), (290, 2750), (350, 2768), (402, 2820), (402, 2920), (345, 2988), (280, 2997), (200, 2980), (138, 2930)]),
    ('Barrel', (1440, 1480), [(1270, 1360), (1300, 1285), (1345, 1240), (1420, 1236), (1500, 1262), (1562, 1340), (1562, 1410), (1520, 1475), (1470, 1489), (1400, 1480), (1320, 1443), (1274, 1410)]),
    ('Barrel', (6600, 620), [(6466, 470), (6535, 370), (6660, 353), (6740, 395), (6765, 480), (6757, 555), (6700, 600), (6600, 630), (6530, 617), (6478, 560)]),
    ('Barrel', (6240, 2305), [(6112, 2160), (6150, 2098), (6220, 2048), (6300, 2044), (6382, 2108), (6398, 2190), (6350, 2275), (6260, 2310), (6180, 2303), (6128, 2255)]),
    ('Barrel', (6695, 3085), [(6544, 2950), (6590, 2868), (6680, 2834), (6770, 2848), (6828, 2930), (6824, 3000), (6780, 3072), (6700, 3097), (6630, 3080), (6565, 3025)]),
    ('Barrel', (7690, 620), [(7552, 480), (7600, 385), (7690, 350), (7780, 372), (7846, 460), (7838, 530), (7780, 604), (7690, 630), (7610, 609), (7560, 552)]),
    ('Barrel', (7720, 2235), [(7590, 2110), (7630, 2036), (7720, 1998), (7790, 1996), (7842, 2045), (7862, 2120), (7845, 2183), (7780, 2226), (7700, 2243), (7640, 2220), (7598, 2165)]),
    ('Barrel', (6200, 1345), [(6088, 1270), (6205, 1098), (6270, 1098), (6348, 1160), (6344, 1208), (6250, 1303), (6190, 1353), (6140, 1361), (6090, 1312)]),
    ('Hammer', (135, 2195), [(184, 1990), (235, 1934), (290, 1948), (407, 2060), (402, 2088), (345, 2140), (300, 2132), (250, 2100), (170, 2215), (140, 2234), (106, 2217), (106, 2185), (215, 2075), (184, 2012)]),
    ('Hammer', (1245, 2120), [(1283, 1935), (1330, 1878), (1370, 1878), (1489, 1992), (1483, 2012), (1430, 2063), (1380, 2045), (1350, 2024), (1270, 2142), (1235, 2154), (1213, 2130), (1223, 2100), (1310, 2010), (1283, 1960)]),
    ('Hammer', (7280, 525), [(7296, 300), (7350, 210), (7400, 213), (7549, 330), (7543, 347), (7490, 423), (7450, 418), (7395, 394), (7300, 543), (7275, 558), (7243, 537), (7260, 500), (7350, 370), (7296, 322)]),
    ('Heart', (1212, 2760), box(1148, 2700, 1278, 2836)),
    ('Heart', (1290, 2890), box(1226, 2828, 1342, 2956)),
    ('Heart', (6675, 1980), box(6606, 1900, 6744, 2054)),
    ('Heart', (6782, 2076), box(6724, 2020, 6836, 2140)),
    ('Load', (1772, 330), [(1720, 362), (1820, 362), (1820, 420), (1897, 470), (1897, 628), (1885, 641), (1840, 648), (1640, 648), (1640, 470), (1720, 420)]),
    ('Load', (1722, 2560), [(1660, 2585), (1800, 2585), (1800, 2690), (1890, 2790), (1890, 3056), (1550, 3056), (1550, 2790), (1660, 2690)]),
    ('Load', (7620, 965), [(7565, 1035), (7690, 1035), (7690, 1140), (7885, 1230), (7885, 1445), (7600, 1492), (7520, 1476), (7438, 1405), (7438, 1300), (7565, 1140)]),
    ('Toy', (590, 2210), [(476, 1965), (500, 1918), (560, 1868), (640, 1843), (720, 1843), (800, 1878), (862, 1950), (881, 2030), (876, 2078), (845, 2085), (818, 2069), (790, 2066), (740, 2050), (680, 2052), (640, 2180), (610, 2220), (580, 2222), (555, 2197), (556, 2163), (585, 2158), (600, 2178), (620, 2150), (652, 2040), (620, 2013), (590, 2004), (560, 2004), (525, 1984), (488, 1984)]),
    ('Toy', (6300, 560), [(6026, 440), (6038, 330), (6110, 218), (6200, 160), (6300, 156), (6420, 188), (6473, 260), (6453, 303), (6390, 339), (6320, 349), (6290, 362), (6345, 520), (6340, 562), (6305, 583), (6262, 563), (6256, 520), (6290, 528), (6300, 510), (6248, 374), (6200, 394), (6110, 414), (6070, 444)]),
    ('Toy', (7625, 2965), [(7556, 2700), (7600, 2648), (7700, 2600), (7800, 2602), (7882, 2660), (7939, 2760), (7936, 2832), (7900, 2849), (7870, 2829), (7820, 2824), (7745, 2806), (7692, 2950), (7670, 2988), (7625, 2988), (7603, 2952), (7608, 2918), (7640, 2922), (7650, 2938), (7712, 2797), (7690, 2784), (7660, 2764), (7620, 2749), (7565, 2744)]),
    ('Toy', (1770, 1190), [(1650, 1100), (1690, 1088), (1730, 1098), (1780, 1037), (1850, 1039), (1942, 1100), (1948, 1150), (1938, 1180), (1978, 1240), (1962, 1282), (1900, 1288), (1780, 1243), (1692, 1188), (1652, 1130)]),
    ('Toy', (7300, 2110), [(7174, 2160), (7208, 2115), (7197, 2060), (7212, 2020), (7290, 1960), (7380, 1935), (7427, 1988), (7500, 1987), (7513, 2030), (7470, 2074), (7380, 2134), (7260, 2189), (7190, 2194)]),
    # The striped frame. Its characters lie on their side: their feet towards the outside.
    ('Kong', (2350, 1140), box(2290, 945, 2750, 1345)),
    ('Mario', (2350, 1790), [(2398, 1615), (2660, 1615), (2660, 1945), (2380, 1945), (2380, 1912), (2296, 1912), (2296, 1840), (2330, 1735), (2398, 1690)]),
    ('Barrel', (2330, 1655), [(2256, 1518), (2392, 1518), (2392, 1700), (2360, 1732), (2256, 1732)]),
    ('Barrel', (2415, 2170), [(2310, 2060), (2500, 2060), (2500, 2246), (2392, 2246), (2350, 2200), (2350, 2112), (2310, 2090)]),
    ('Fire', (2440, 2390), [(2365, 2262), (2545, 2262), (2560, 2300), (2680, 2300), (2740, 2400), (2740, 2450), (2665, 2455), (2655, 2475), (2560, 2475), (2520, 2532), (2365, 2532)]),
    ('Barrel', (2340, 2305), [(2262, 2205), (2375, 2205), (2375, 2242), (2412, 2262), (2412, 2300), (2380, 2342), (2360, 2376), (2262, 2376)]),
    ('Mario', (5690, 1130), [(5415, 955), (5742, 955), (5742, 1295), (5345, 1295), (5345, 1140), (5360, 1110), (5400, 1055)]),
    ('Heart', (5318, 1488), box(5278, 1452, 5352, 1526)),
    ('Heart', (5354, 1530), box(5328, 1506, 5376, 1560)),
    ('Heart', (5378, 1566), [(5352, 1552), (5376, 1546), (5398, 1550), (5394, 1572), (5388, 1586), (5352, 1586)]),
    ('Kong', (5650, 1760), [(5306, 1590), (5386, 1590), (5400, 1580), (5680, 1580), (5680, 1935), (5306, 1960)]),
    ('Pauline', (5650, 2300), box(5262, 2200, 5682, 2472)),
    ('Kong', (3300, 3340), [(3226, 2880), (3580, 2880), (3580, 3282), (3540, 3282), (3540, 3360), (3226, 3360)]),
    ('Barrel', (3715, 3070), box(3620, 2940, 3782, 3082)),
    ('Barrel', (3915, 3335), box(3790, 3222, 3984, 3344)),
    ('Barrel', (4155, 3300), box(4014, 3156, 4246, 3308)),
    ('Mario', (4570, 3230), [(4722, 2855), (4880, 2855), (4880, 3080), (4722, 3278), (4420, 3278), (4420, 2940), (4722, 2940)]),
]
PLAIN = ('Flame', 'Barrel', 'Hammer', 'Heart', 'Load', 'Toy')
RING = (2200, 5800)

flat = Image.open(FLAT).convert('RGBA')
if flat.size != FULL:
    sys.exit(f'{FLAT}: expected {FULL[0]} x {FULL[1]}, got {flat.size[0]} x {flat.size[1]}')
big = np.asarray(flat).astype(np.float32)
pre = np.dstack([big[..., :3] * big[..., 3:] / 255, big[..., 3]])       # the opening fades out


def inside(points):
    im = Image.new('L', FULL)
    ImageDraw.Draw(im).polygon(points, fill=255)
    return np.asarray(im) > 0


yy, xx = np.mgrid[0:H, 0:W].astype(np.float32) + .5
# --- The bezel without its pieces, still flat ---
clean = pre.copy()


def between(y0, y1, x0, x1, src):
    """Rows y0 to y1 of the stripes made again from these two: each edge goes straight
    from its place in the first to its place in the second."""
    a, b = src[y0, x0:x1], src[y1, x0:x1]

    def marks(row):
        # Its edges: where it changes the most, one for each change.
        step = np.abs(np.diff(nd.gaussian_filter1d(row, 2, axis=0), axis=0)).sum(1)
        top = (step == nd.maximum_filter1d(step, 25)) & (step > 12)
        return np.flatnonzero(top)
    ea, eb = marks(a), marks(b)
    if len(ea) != len(eb):
        sys.exit(f'stripes: {len(ea)} edges on {y0}, {len(eb)} on {y1}: {ea + x0} {eb + x0}')
    n = np.arange(x1 - x0, dtype=np.float32)
    ka, kb = np.r_[0, ea, n[-1]], np.r_[0, eb, n[-1]]
    out = np.empty((y1 - y0 + 1, x1 - x0, 4), np.float32)
    for i in range(y1 - y0 + 1):
        u = i / (y1 - y0)
        k = ka + (kb - ka) * u
        from_a, from_b = np.interp(n, k, ka), np.interp(n, k, kb)
        for c in range(4):
            out[i, :, c] = np.interp(from_a, n, a[:, c]) * (1 - u) + np.interp(from_b, n, b[:, c]) * u
    return out


ring = pre.copy()
for y0, y1, x0, x1 in ((920, 1410, 2170, 2800), (1410, 2010, 2170, 2800), (2010, 2545, 2170, 2840),
                       (930, 1400, 5200, 5800), (1400, 2050, 5200, 5800), (2050, 2500, 5180, 5800)):
    ring[y0:y1 + 1, x0:x1] = between(y0, y1, x0, x1, pre)
# Under the screen, the copyright line left out: the opening above it is the same all along.
turned = pre.transpose(1, 0, 2).copy()
turned[3200:4720, 2850:2936] = turned[3610, 2850:2936]
turned[4790, 2850:] = turned[4400, 2850:]     # straight up to there, under the hammer
for x0, x1 in ((3222, 4400), (4400, 4790), (4790, 4888)):
    ring[2850:, x0:x1 + 1] = between(x0, x1, 2850, 3429, turned).transpose(1, 0, 2)

plain = np.array((*pre[20, 20, :3], 255), np.float32)
print('orange', plain)


# What stands behind some of them, by their place in the list: a ladder (across from,
# to, down to there, what its rungs are apart), the top of a girder (where one end of
# it is, how it slopes, how far to look for the same).
LADDERS = {0: (246, 292, 1290, 76), 6: (232, 368, 3010, 74), 7: (1328, 1478, 1500, 78), 12: (7538, 7682, 2260, 74), 13: (6195, 6340, 1165, 73),
           24: (455, 596, 2230, 72)}
GIRDERS = {5: (150, 1435, .2069, -130), 6: (150, 2965, .1724, 200), 7: (1240, 1426, .2271, 170), 8: (6110, 759, -.2926, -250), 12: (7220, 2337, -.2167, -200),
           22: (1240, 2992, .1864, -325)}


masks = []
rest = np.abs(pre - plain).max(2) > 30
for i, (kind, _, points) in enumerate(PIECES):
    on_ring = RING[0] < points[0][0] < RING[1]
    m = inside(points)
    m &= np.abs(pre - ring).max(2) > 26 if on_ring else rest
    if not on_ring:                         # with the bits of its outline the points left out
        x0, x1 = min(x for x, _ in points) - 30, max(x for x, _ in points) + 30
        y0, y1 = min(y for _, y in points) - 30, max(y for _, y in points) + 30
        s = np.s_[max(y0, 0):y1, max(x0, 0):x1]
        parts, n = nd.label(rest[s] & ~m[s], np.ones((3, 3)))
        size = np.bincount(parts.ravel())
        near = np.unique(parts[nd.binary_dilation(m[s], iterations=2)])
        cut = np.r_[parts[0], parts[-1], parts[:, 0], parts[:, -1]]     # goes on further: something else
        m[s] |= np.isin(parts, [q for q in near if q and q not in cut and size[q] < (900 if i in LADDERS else 2600)])
    else:
        for _, _, later in PIECES[i + 1:]:
            if RING[0] < later[0][0] < RING[1]:
                m &= ~inside(later)
        x0, y0 = np.min(points, 0) - 10     # not the hairs along the stripes' edges
        x1, y1 = np.max(points, 0) + 10
        s = np.s_[y0:y1, x0:x1]
        m[s] &= nd.binary_dilation(nd.binary_opening(m[s], np.ones((4, 4))), iterations=5)
        if kind == 'Fire':
            m[s] &= ~nd.binary_opening(m[s] & ~nd.binary_opening(m[s], np.ones((1, 9))), np.ones((26, 1)))
        # Red on red, white on white: the holes of its outline over one stripe are its own.
        closed = nd.binary_closing(np.pad(m[s], 12), np.ones((7, 7)))[12:-12, 12:-12]
        holes, n = nd.label(nd.binary_fill_holes(closed) & ~m[s])
        for q, hs in enumerate(nd.find_objects(holes), 1):
            h = holes[hs] == q
            what = ring[s][hs][h]
            if h.sum() < 60 or (np.abs(what - np.median(what, 0)).max(1) < 60).mean() > .75:
                m[s][hs] |= h
    masks.append(m)
    ys, xs = np.nonzero(nd.binary_dilation(m, iterations=14 if i in LADDERS and kind != 'Flame' else 4))
    if on_ring:
        clean[ys, xs] = ring[ys, xs]
        continue
    around = nd.binary_dilation(m, iterations=4)[ys, xs]
    clean[ys[around], xs[around]] = plain
    if i in LADDERS:
        x0, x1, low, apart = LADDERS[i]
        k = (xs >= x0) & (xs < x1) & (ys < low)
        for y in np.unique(ys[k]):          # downwards: from what is there already
            across = xs[k][ys[k] == y]
            clean[y, across] = clean[y - apart, across]
    if i in GIRDERS:
        x0, y0, slope, aside = GIRDERS[i]
        k = ys >= y0 + slope * (xs - x0) - 3
        clean[ys[k], xs[k]] = clean[(ys[k] + slope * aside + .5).astype(int), xs[k] + aside]

# --- The relief, with the pieces and without ---
tool = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'relief_dkong.py')
with tempfile.TemporaryDirectory() as tmp:
    whole, bare, bare_out = (os.path.join(tmp, n) for n in ('whole.png', 'bare.png', 'bare_out.png'))
    straight = np.dstack([clean[..., :3] * 255 / np.maximum(clean[..., 3:], 1), clean[..., 3]])
    Image.fromarray(np.clip(straight + .5, 0, 255).astype(np.uint8)).save(bare, compress_level=1)
    other = subprocess.Popen([sys.executable, tool, FLAT, whole])
    sys.argv = [tool, bare, bare_out]
    r = runpy.run_path(tool)
    if other.wait():
        sys.exit('relief_dkong.py failed')
    F, C = (np.asarray(Image.open(n).convert('RGBA').resize((W, H), Image.BOX)).astype(np.float32) for n in (whole, bare_out))
F, C = (v[..., :3] * v[..., 3:] / 255 for v in (F, C))      # the hole is black

# --- The pieces, and what is behind each ---
half_masks = [np.asarray(Image.fromarray(m.astype(np.uint8) * 255).resize((W, H), Image.BOX)) / 255 for m in masks]
changed = np.abs(F - C).max(2) > 1.5
sprites, backs = [], []
REACH = SHADOW // 2


def bounds(m, grow=0):
    ys, xs = np.flatnonzero(m.any(1)), np.flatnonzero(m.any(0))
    return max(xs[0] - grow, 0), max(ys[0] - grow, 0), min(xs[-1] + 1 + grow, W), min(ys[-1] + 1 + grow, H)


for i, m in enumerate(half_masks):
    x0, y0, x1, y1 = bounds(m > .1, REACH)
    s = np.s_[y0:y1, x0:x1]
    own = nd.distance_transform_edt(m[s] <= .5)
    mine = own < REACH
    for j, o in enumerate(half_masks):      # the shadow of the nearest one
        if j != i and (o[s] > .5).any():
            mine &= own <= nd.distance_transform_edt(o[s] <= .5)
    mine &= changed[s] | (m[s] > .1)
    solid = m[s] > .5
    mine |= solid
    f, c = F[s], C[s]
    a = np.maximum(1 - f / np.maximum(c, 1), (f - c) / np.maximum(255 - c, 1)).max(2)
    a = np.where(nd.binary_erosion(solid), 1, np.clip(a, 0, 1)) * mine
    # Further than its outline, only the shade it throws, black.
    shade = np.clip(1 - np.where(c > 24, f / np.maximum(c, 1), 0).max(2), 0, 1) * (c.max(2) > 24) * mine
    out = nd.distance_transform_edt(~solid) > 1.5
    a = np.where(out, shade, a)
    a[a < .012] = 0
    shown = np.where(out[..., None], 0, np.clip(f - (1 - a[..., None]) * c, 0, 255 * a[..., None]))
    bx0, by0, bx1, by1 = bounds(a > 0)
    sprite = np.dstack([shown, a * 255])[by0:by1, bx0:bx1]
    sprites.append((x0 + bx0, y0 + by0, sprite))
    backs.append((x0 + bx0, y0 + by0, C[s][by0:by1, bx0:bx1]))
    if PIECES[i][0] == 'Fire':
        blue = (x0 + bx0, y0 + by0, sprite[..., [2, 1, 0, 3]])
        blue[2][..., 1] = np.maximum(sprite[..., 1], .45 * (sprite[..., 0] - sprite[..., 1]))
sprites.append(blue)


def pack(pics):
    """Row by row, the tallest first, a pixel between them."""
    places, x, y, row = [None] * len(pics), 0, 0, 0
    for i in sorted(range(len(pics)), key=lambda i: -pics[i][2].shape[0]):
        h, w = pics[i][2].shape[:2]
        if x + w > ATLAS:
            x, y, row = 0, y + row + 2, 0
        places[i] = (x, y)
        x, row = x + w + 2, max(row, h)
    sheet = np.zeros((y + row, ATLAS, pics[0][2].shape[2]), np.float32)
    for (u, v), (_, _, pic) in zip(places, pics):
        sheet[v:v + pic.shape[0], u:u + pic.shape[1]] = pic
    return places, Image.fromarray(np.clip(sheet + .5, 0, 255).astype(np.uint8))


at, sheet = pack(sprites)
at_back, sheet_back = pack(backs)
# Its colours, no longer multiplied by its alpha: SDL's software renderer only
# blends triangles that way.
cut = np.asarray(sheet).astype(float)
cut[..., :3] = np.minimum(255, cut[..., :3] * 255 / np.maximum(cut[..., 3:], 1) + .5)
Image.fromarray(cut.astype(np.uint8)).save(f'{OUT}/cadre-pieces.png', optimize=True)
sheet_back.save(f'{OUT}/cadre-fond.png', optimize=True)
with open(LIST, 'w', encoding='utf-8', newline='\n') as f:
    f.write('// Made by tools/living_dkong.py: the pieces of the bezel that move, the later over the earlier.\n'
            '// Kind, x, y, width, height in the bezel\'s units, the point it turns about, its place in\n'
            '// cadre-pieces.png and in cadre-fond.png (one pixel there is two units).\n')
    for i, (x, y, pic) in enumerate(sprites):
        kind, pivot = (PIECES[i][0], PIECES[i][1]) if i < len(PIECES) else ('BlueFire', PIECES[[p[0] for p in PIECES].index('Fire')][1])
        back = at_back[i] if i < len(PIECES) else (0, 0)
        f.write(f'{{{kind}, {2 * x}, {2 * y}, {2 * pic.shape[1]}, {2 * pic.shape[0]}, {pivot[0]}, {pivot[1]}, {at[i][0]}, {at[i][1]}, {back[0]}, {back[1]}}},\n')
print(sheet.size, sheet_back.size)

# --- What the light of the screen does to it, without the pieces: they get theirs apart ---
art, k, rim, glass, badge = r['art'] * r['alpha'][..., None], r['k'], r['rim'], r['glass'], r['badge']
nx, ny = -r['gx'] * k, -r['gy'] * k
ux, uy = r['direction'](rim, 8)             # away from the screen
high = art.min(2) > 200
edge = np.zeros((H, W), np.float32)         # the risers of the stripes' steps, that face the screen
yi, xi = np.mgrid[0:H, 0:W]
for q in range(9, 0, -1):
    there = high[np.clip(yi + uy * q, 0, H - 1).astype(int), np.clip(xi + ux * q, 0, W - 1).astype(int)]
    edge = np.where(~high & there, 1 - (q - 1) / 9, edge)
edge = nd.gaussian_filter(edge, .9) * ((rim > 0) & (badge > 2) & (xx > RING[0] / 2) & (xx < RING[1] / 2)) * (1 - k)
nx, ny = nx - 1.1 * ux * edge, ny - 1.1 * uy * edge
for x, y, radius in r['BADGES']:
    u, v = (xx - x) / radius, (yy - y) / radius
    d = np.hypot(u, v)
    dome = np.where(d < .8, .55, np.where(d < .91, -.7, .9)) * (d < 1)
    nx, ny = nx + u * dome, ny + v * dome
nz = 1 / np.sqrt(1 + nx * nx + ny * ny)
nx, ny = nx * nz, ny * nz
inward = np.where(xx < W / 2, 1, -1).astype(np.float32)
hole = np.clip(.5 - rim, 0, 1) * (1 - r['alpha'])
near = np.clip(glass / np.maximum(glass - rim, 1e-3), 0, 1)
wall_x, wall_y = r['nx'], r['ny']
seen = np.clip(.5 + glass, 0, 1)            # nothing on the game
for name, lx, ly, lz in (('cote', .86, 0, .42), ('bas', .12, .86, .42), ('haut', .30, -.80, .42)):
    lam = np.clip(nx * lx * inward + ny * ly + nz * lz - .12, 0, None) / .88
    shine = np.clip(lam, 0, 1) ** 7 * .35 * (1 - hole)
    pic = art / 255 * lam[..., None] + shine[..., None] * np.array((1, .95, .85), np.float32)
    facing = {'cote': np.abs(wall_x), 'bas': np.clip(-wall_y, 0, 1), 'haut': np.clip(wall_y, 0, 1)}[name]
    pic += (hole * (.05 + .30 * facing) * (.35 + .65 * near))[..., None]
    pic = np.clip(pic * seen[..., None], 0, 1) * 255
    small = np.dstack([np.asarray(Image.fromarray(pic[..., c].astype(np.float32)).resize(SMALL, Image.BOX)) for c in range(3)])
    Image.fromarray((small + .5).astype(np.uint8)).save(f'{OUT}/cadre-{name}.png', optimize=True)
