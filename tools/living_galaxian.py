#!/usr/bin/env python3
"""What Galaxian's 21:9 bezel needs to come alive (src/core/galaxian_bezel.h): the
surface of its planets, dots all around them so that they can turn; its comets,
straightened; the recess of the screen with its shadow, and what the light of the
screen does to it, from the side, from below and from above.

    living_galaxian.py flat_bezel.png out_folder pieces_header.h

The first is the flat drawing relief_bezel.py works on (git show
1911a67:artwork/galaxian/galaxian_bezel_wide.png). Writes planetes.png,
cometes.png, creux.png and creux-{cote,bas,haut}.png in out_folder
(artwork/galaxian_hd), and where everything is (src/core/galaxian_bezel_pieces.h).
Needs numpy, scipy and Pillow.
"""
import os
import runpy
import sys
import tempfile
import numpy as np
from PIL import Image
from scipy import ndimage as nd

if len(sys.argv) != 4:
    sys.exit(__doc__)
FLAT, OUT, HEADER = sys.argv[1:4]
os.makedirs(OUT, exist_ok=True)
with tempfile.TemporaryDirectory() as tmp:
    sys.argv = ['relief_bezel.py', FLAT, os.path.join(tmp, 'relief.png')]
    R = runpy.run_path(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'relief_bezel.py'))
W, H, K, xx, yy, art, dist, smooth = (R[k] for k in ('W', 'H', 'K', 'xx', 'yy', 'art', 'dist', 'smooth'))
rng = np.random.default_rng(1979)


def save(name, a):
    Image.fromarray((np.clip(a, 0, 1) * 255 + .5).astype(np.uint8)).save(os.path.join(OUT, name), optimize=True)


# --- The planets: where they are, and which side the screen lights ---
blurred = nd.gaussian_filter(art, 3)
th = np.linspace(0, 2 * np.pi, 72, endpoint=False)
planets = []
for p in R['PLANETS'] + R['RINGED']:
    x, y, r = (v * K for v in p[:3])

    def ink(px, py, q):
        return blurred[np.clip(py + np.sin(th) * q, 0, H - 1).astype(int), np.clip(px + np.cos(th) * q, 0, W - 1).astype(int)]
    _, x, y, r = max((float((ink(x + dx, y + dy, r + d - 3) - ink(x + dx, y + dy, r + d + 5)).mean()), x + dx, y + dy, r + d)
                     for dx in range(-6, 7, 2) for dy in range(-6, 7, 2) for d in range(-5, 6))
    ring = (p[3] * K, p[4] * K, float(np.radians(p[5]))) if len(p) > 3 else (0., 0., 0.)
    planets.append((x, y, r) + ring)

# --- Their surface. At each point of a ball, how much light it takes to turn it white:
# the drawing's dots, thick where there is much light, a few where there is little. ---
KINDS = [(120, 2), (75, 2), (42, 2), (26, 1)]           # radius, how many different ones
CUTS = [.10, .28, .50, .72, .93]                        # of the surface white, at each level of light


def noise3(p, size):
    """Soft noise in space, its waves about `size` long."""
    n = 64
    v = nd.gaussian_filter(rng.normal(0, 1, (n, n, n)), 1.0, mode='wrap')
    return nd.map_coordinates(v / v.std(), [c / size * 5 + 11 for c in p], order=1, mode='grid-wrap')


cells, sheets = [], []
for radius, count in KINDS:
    turn, high = int(round(2 * np.pi * radius)), int(round(np.pi * radius))
    for _ in range(count):
        lon, lat = np.meshgrid(np.arange(turn) / turn * 2 * np.pi, (np.arange(high) + .5) / high * np.pi - np.pi / 2)
        unit = np.stack([np.cos(lat) * np.sin(lon), np.sin(lat), np.cos(lat) * np.cos(lon)])
        p = unit * radius
        dots = noise3(p, 7.5) + .45 * noise3(p, 13) + .55 * noise3(p, max(30, radius * .55))
        for _ in range(int(radius / 11)):               # craters: dark, their edge light
            c = rng.normal(0, 1, 3)
            c /= np.linalg.norm(c)
            size = radius * rng.uniform(.07, .19)
            far = np.arccos(np.clip(np.tensordot(c, unit, 1), -1, 1)) * radius / size
            dots += 1.5 * smooth(1, .7, far) - 1.1 * np.exp(-((far - 1.12) / .16) ** 2)
        order = np.sort(rng.choice(dots.ravel(), 60000 if dots.size > 60000 else dots.size, replace=False, p=(np.cos(lat) / np.cos(lat).sum()).ravel()))
        v, u = np.gradient(dots)
        soft = np.maximum(np.hypot(u * np.maximum(np.cos(lat), .2), v), .12) * 1.1
        before = np.zeros_like(dots)
        layers = []
        for cut in CUTS:
            upto = np.clip((order[int(cut * (len(order) - 1))] - dots) / soft + .5, 0, 1)
            layers.append(np.hstack([upto - before, (upto - before)[:, :turn // 2 + 2]]))    # half a turn more: what is seen
            before = upto
        sheets.append((radius, layers))
x = y = column = 0
wide = 4120
sheet = np.zeros((2048, wide), np.float32)
for radius, layers in sorted(sheets, key=lambda s: -s[0]):
    h, w = layers[0].shape
    if y + 5 * (h + 2) > sheet.shape[0]:
        x, y, column = x + column + 2, 0, 0
    column = max(column, w)
    cells.append((radius, x, y, w, h, int(round(2 * np.pi * radius))))
    for k, layer in enumerate(layers):
        sheet[y + k * (h + 2):y + k * (h + 2) + h, x:x + w] = layer
    y += 5 * (h + 2)
used = x + column
assert used <= wide, used
used = (used + 3) // 4 * 4
foot = (max(c[2] + 5 * (c[4] + 2) for c in cells) + 3) // 4 * 4
save('planetes.png', sheet[:foot, :used])

# --- The comets: their drawn trails, each straightened along its curve ---
clear = art.copy()
for x, y, r, long, short, slope in planets:
    clear[(xx - x) ** 2 + (yy - y) ** 2 < (r + 7) ** 2] = 0
    if long:
        u, v = (xx - x) * np.cos(slope) + (yy - y) * np.sin(slope), (yy - y) * np.cos(slope) - (xx - x) * np.sin(slope)
        clear[(u / (long + 9)) ** 2 + (v / (short + 9)) ** 2 < 1] = 0
parts, _ = nd.label(nd.binary_dilation(clear > 110, iterations=2))
found = nd.find_objects(parts)
corners = np.array([(s[1].start, s[0].start) for s in found])
sizes = np.array([max(s[0].stop - s[0].start, s[1].stop - s[1].start) for s in found])


def part(corner):
    far = np.abs(corners - corner).max(1) + 1000 * (sizes < 38)
    assert far.min() <= 14, corner
    return int(far.argmin()) + 1


# The corner of each one's parts in the drawing: some pass behind a planet.
TRAILS = [[(114, 202)], [(56, 816)], [(76, 1272)], [(910, 144)], [(843, 560), (778, 1040), (795, 1000)], [(952, 1297)], [(873, 1438)],
          [(1345, 138), (1705, 76)], [(1912, 182), (2217, 134)],
          [(2583, 109)], [(2679, 420), (2932, 594)], [(2653, 638)], [(2690, 1181)], [(2690, 1494)],
          [(3402, 240)], [(3158, 618)], [(3143, 1016)], [(3121, 1192)]]
JOINTS = 28
trails, rows = [], []
for group in TRAILS:
    own = np.isin(parts, [part(c) for c in group])
    ink = np.where(own, art, 0) / 255
    py, px = np.nonzero(ink > .5)
    pick = rng.choice(len(px), min(len(px), 4000), replace=False)
    pts = np.stack([px[pick], py[pick]], 1).astype(float)
    # Its foot is the lowest end; the tip the farthest point from it.
    a = pts[np.argmax(pts[:, 1] - .001 * pts[:, 0])]
    b = pts[np.argmax(((pts - a) ** 2).sum(1))]
    t = np.clip((pts - a) @ (b - a) / ((b - a) ** 2).sum(), 0, 1)
    fine = np.linspace(0, 1, 400)

    def basis(q):
        return np.stack([(1 - q) ** 4, 4 * q * (1 - q) ** 3, 6 * q * q * (1 - q) ** 2, 4 * q ** 3 * (1 - q), q ** 4], 1)
    for _ in range(60):
        # Every stretch counts as much, however thick.
        weight = 1 / np.maximum(np.histogram(t, 24, (0, 1))[0], 4)[np.minimum((t * 24).astype(int), 23)]
        m = basis(t) * np.sqrt(weight)[:, None]
        ctrl = np.linalg.lstsq(m, pts * np.sqrt(weight)[:, None], rcond=None)[0]
        curve = basis(fine) @ ctrl
        near = ((pts[:, None] - curve[None]) ** 2).sum(2).argmin(1)
        t = fine[near]
        t = (t - t.min()) / max(t.max() - t.min(), 1e-6)
    step = np.r_[0, np.cumsum(np.hypot(*np.diff(curve, axis=0).T))]
    length = step[-1]
    long = int(round(length))
    s = np.linspace(0, length, long)
    cx, cy = np.interp(s, step, curve[:, 0]), np.interp(s, step, curve[:, 1])
    tx, ty = np.gradient(cx), np.gradient(cy)
    size = np.hypot(tx, ty)
    tx, ty = tx / size, ty / size
    off = np.sqrt(((pts[:, None] - curve[None]) ** 2).sum(2).min(1))
    half = int(np.ceil(np.percentile(off, 99.7))) + 6
    across = np.arange(-half, half + 1)
    strip = nd.map_coordinates(ink, [cy[None] + across[:, None] * tx[None], cx[None] - across[:, None] * ty[None]], order=1)
    fade = np.minimum(s / 60, 1) * np.minimum((length - s) / 25, 1)    # some are cut short in the drawing
    lost = 1 - strip.sum() / max(ink.sum(), 1)
    rows.append(strip * fade ** .7)
    at = np.linspace(0, length, JOINTS)
    trails.append((long, half, np.stack([np.interp(at, s, cx), np.interp(at, s, cy)], 1)))
    print('trail', group[0], 'long', long, 'half', half, 'lost %.1f %%' % (100 * lost))
wide = max(r.shape[1] for r in rows)
wide = (wide + 5) // 4 * 4
sheet = np.zeros((sum(r.shape[0] + 2 for r in rows) + 66, wide), np.float32)
tops, y = [], 0
for r in rows:
    sheet[y:y + r.shape[0], :r.shape[1]] = r
    tops.append(y)
    y += r.shape[0] + 2
# A star, and a soft spot.
q = np.hypot(*np.mgrid[-31.5:32, -31.5:32])
sheet[y:y + 64, :64] = smooth(28, 15, q)
sheet[y:y + 64, 66:130] = np.clip(1 - q / 31, 0, 1) ** 2
save('cometes.png', sheet)

# --- The recess: over everything, with the shadow of its lip on the drawing ---
x0, x1, y0, y1 = 1300, 2800, 0, H
edge = R['WALL'] + R['LIP']
white = R['frame'](np.full((H, W), 255, np.float32))
wall = R['frame'](np.zeros((H, W), np.float32))
alpha = np.where(dist < 0, 0, 1 - (white - wall) / 255)
shade = np.where(alpha > .002, wall / 255 / np.maximum(alpha, .002), 0)
save('creux.png', np.dstack([shade] * 3 + [alpha])[y0:y1, x0:x1])
gy, gx = np.gradient(dist)
size = np.maximum(np.hypot(gx, gy), 1e-3)
gx, gy = gx / size, gy / size                           # away from the screen
b = np.clip(dist / edge, 0, 1)
walls = np.clip(dist / 3, 0, 1) * smooth(edge + 1, edge - 6, dist) * (.55 + .45 * np.sin(np.pi * b))
for name, facing in (('cote', np.abs(gx)), ('bas', np.clip(-gy, 0, 1)), ('haut', np.clip(gy, 0, 1))):
    grey = walls * (.05 + .40 * facing)
    save(f'creux-{name}.png', np.asarray(Image.fromarray(grey.astype(np.float32)).resize((W // 2, H // 2), Image.BOX)))


def f(v):
    s = f'{v:.1f}'
    return s + 'f'


with open(HEADER, 'w') as h:
    h.write('// Made by tools/living_galaxian.py: where the planets and the comets of Galaxian\'s\n// 21:9 bezel are, in its pixels, and their pictures.\n#pragma once\n\n#include "galaxian_bezel.h"\n\nnamespace ae::galaxian_pieces {\n\n')
    h.write('// Middle, radius; the ring: half its length and its width, its slope.\ninline constexpr GalaxianBezel::Planet kPlanets[] = {\n')
    for p in planets:
        h.write('    {' + ', '.join(f(v) for v in p[:5]) + f', {p[5]:.3f}f}},\n')
    h.write('};\n// planetes.png: radius it is made for, left, top, width (a turn and a half), height of a\n// layer (5, two pixels apart), a turn.\ninline constexpr GalaxianBezel::Surface kSurfaces[] = {\n')
    for c in cells:
        h.write('    {' + ', '.join(f'{v}.0f' for v in c) + '},\n')
    h.write('};\n// cometes.png: top, length, half width; then its line, from the foot to the tip.\ninline constexpr GalaxianBezel::Trail kTrails[] = {\n')
    for top, (long, half, line) in zip(tops, trails):
        h.write(f'    {{{top}.0f, {long}.0f, {half}.0f, {{{{' + ', '.join('{' + f(a) + ', ' + f(b) + '}' for a, b in line) + '}}},\n')
    h.write(f'}};\ninline constexpr float kSpots = {y}.0f; // a star, then a soft spot, 64 wide, the second at 66\ninline constexpr float kRecess[] = {{{x0}.0f, {y0}.0f, {x1 - x0}.0f, {y1 - y0}.0f}}; // creux.png\n\n}} // namespace ae::galaxian_pieces\n')
print('planetes', used, foot, 'cometes', wide, sheet.shape[0])
