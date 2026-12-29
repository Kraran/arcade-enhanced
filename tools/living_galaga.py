#!/usr/bin/env python3
"""What Galaga's 21:9 bezel needs to come alive (src/core/galaga_bezel.h): its creatures
and planets cut out, the blue trails alone, without the stars, and what the light of the
screen does to all of them, from the side, from below and from above.

    living_galaga.py flat_bezel.png out_folder pieces.h

The first is the flat drawing relief_galaga.py works on; that script does the reliefs
here too. Writes pieces.png, fond.png and cadre-{cote,bas,haut}.png in out_folder
(artwork/galaga_hd), and the list of the pieces (src/core/galaga_bezel_pieces.h).
Needs numpy, scipy and Pillow.
"""
import os
import runpy
import sys
import tempfile
import numpy as np
from PIL import Image, ImageDraw
from scipy import ndimage as nd
from scipy.spatial import ConvexHull

if len(sys.argv) != 4:
    sys.exit(__doc__)
FLAT, OUT, HEADER = sys.argv[1:4]
os.makedirs(OUT, exist_ok=True)
with tempfile.TemporaryDirectory() as tmp:
    sys.argv = ['relief_galaga.py', FLAT, os.path.join(tmp, 'relief.png')]
    R = runpy.run_path(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'relief_galaga.py'))
W, H, xx, yy, soft, smooth, art, disc = (R[k] for k in ('W', 'H', 'xx', 'yy', 'soft', 'smooth', 'art', 'disc'))
beast, dist, down, edge, PLANETS = (R[k] for k in ('beast', 'dist', 'down', 'edge', 'PLANETS'))
r, g, b = art[..., 0], art[..., 1], art[..., 2]

# The creatures: kind, box in the drawing at half its size, squadron (0 to 5 from left to
# right, 6 above the screen), in the order they fly.
FLY, TAILED, SCORPION, CRAB, FAMILY = range(5)
CREATURES = [
    (SCORPION, (190, 399, 390, 594), 0), (SCORPION, (136, 604, 346, 791), 0), (SCORPION, (220, 777, 435, 950), 0),
    (TAILED, (146, 993, 343, 1238), 0), (TAILED, (188, 1238, 388, 1511), 0),
    (TAILED, (601, 100, 823, 264), 1), (TAILED, (640, 301, 843, 455), 1), (TAILED, (720, 470, 916, 601), 1),
    (CRAB, (643, 789, 852, 948), 1), (CRAB, (634, 1045, 880, 1233), 1),
    (FLY, (1480, 35, 1700, 211), 2), (FLY, (1394, 164, 1615, 290), 2), (FLY, (1276, 266, 1468, 473), 2),
    (FLY, (1104, 531, 1343, 672), 2), (FLY, (1092, 651, 1313, 797), 2), (FLY, (1134, 711, 1352, 904), 2),
    (CRAB, (1102, 996, 1280, 1151), 2), (CRAB, (1148, 1207, 1354, 1384), 2), (CRAB, (1111, 1415, 1353, 1619), 2),
    (SCORPION, (2662, 409, 2859, 592), 3), (SCORPION, (2552, 612, 2747, 790), 3), (SCORPION, (2701, 700, 2897, 883), 3),
    (FAMILY, (2577, 955, 2839, 1362), 3),
    (FLY, (3213, 101, 3427, 284), 4), (FLY, (3143, 294, 3386, 456), 4), (FLY, (3082, 499, 3303, 646), 4),
    (TAILED, (3209, 967, 3375, 1188), 4), (TAILED, (3109, 1140, 3280, 1337), 4), (TAILED, (3066, 1317, 3181, 1473), 4),
    (CRAB, (3682, 181, 3885, 331), 5), (CRAB, (3615, 421, 3883, 626), 5),
    (FLY, (3751, 985, 3956, 1131), 5), (FLY, (3655, 1155, 3871, 1304), 5), (FLY, (3601, 1339, 3803, 1476), 5),
    (FAMILY, (1720, 11, 2089, 302), 6),
]
CLOSE = {FLY: 5, TAILED: 3, SCORPION: 6, CRAB: 20, FAMILY: 3}   # what gaps of theirs are filled
PAD = 12
FINE, ROUGH = .8, .4            # of the cells, on that half size


def hull_of(m):
    y, x = np.nonzero(m)
    p = np.stack([x, y], 1)
    hull = p[ConvexHull(p).vertices]
    im = Image.new('1', m.shape[::-1])
    ImageDraw.Draw(im).polygon([tuple(map(int, v)) for v in hull], fill=1)
    return np.asarray(im)


def ball(q):
    y, x = np.mgrid[-q:q + 1, -q:q + 1]
    return np.hypot(x, y) <= q + .3


# --- Who owns each patch ---
lab, n = nd.label(nd.binary_dilation(beast, iterations=2))
owner = np.full(n + 1, -1)
sizes = np.bincount(lab.ravel(), minlength=n + 1)
for i, s in enumerate(nd.find_objects(lab)):
    x0, y0, x1, y1 = s[1].start, s[0].start, s[1].stop, s[0].stop
    if sizes[i + 1] < 60:
        continue
    best = 0
    for c, (_, q, _) in enumerate(CREATURES):
        w, h = min(x1, q[2] + 3) - max(x0, q[0] - 3), min(y1, q[3] + 3) - max(y0, q[1] - 3)
        if w < (x1 - x0) * .9 or h < (y1 - y0) * .9:
            continue
        like = (x1 - x0) * (y1 - y0) / ((q[2] - q[0]) * (q[3] - q[1]))      # the smallest box that holds it
        if like > best:
            best, owner[i + 1] = like, c
masks = []
for c, (kind, q, _) in enumerate(CREATURES):
    m = np.zeros((H, W), bool)
    s = np.s_[max(0, q[1] - 30):q[3] + 30, max(0, q[0] - 30):q[2] + 30]
    own = (owner[lab[s]] == c) & beast[s]
    m[s] = nd.binary_closing(np.pad(own, 20), ball(CLOSE[kind]))[20:-20, 20:-20] | own
    if kind == CRAB:                                        # a body, not a ring
        m = nd.binary_fill_holes(m)
    assert m.any(), c
    masks.append(m)
every = np.any(masks, 0)

# A crab's own blue is not a trail: all that is between its legs goes with it.
crabs = np.zeros((H, W), bool)
for (kind, q, _), m in zip(CREATURES, masks):
    if kind == CRAB:
        s = np.s_[max(0, q[1] - 60):q[3] + 60, max(0, q[0] - 60):q[2] + 60]
        crabs[s] |= hull_of(m[s])

# --- The blue trails: under the creatures and the stars, guessed from what is around ---
blue = (b > 90) & (b > r * 1.7) & (b > g * 1.7)
hidden = nd.binary_dilation(every | crabs, ball(9)) | (disc > 0) | nd.binary_dilation(beast, ball(4))
white = (art.min(2) > 70) & ~hidden
hidden |= nd.binary_dilation(white, ball(3))
known = np.where(hidden, 0, 1).astype(np.float32)
guess = np.zeros((H, W), np.float32)
weight = np.zeros((H, W), np.float32)
for q in (6, 14, 32, 70):
    k = nd.gaussian_filter(known, q)
    v = nd.gaussian_filter(known * np.minimum(b / 204, 1) * blue, q) / np.maximum(k, 1e-6)
    use = (weight == 0) & (k > .12)
    guess[use], weight[use] = v[use], 1
rng = np.random.default_rng(5)
grain = nd.gaussian_filter(rng.normal(0, 1, (H, W)), 2.2)
filled = guess + .16 * grain / grain.std() > .5          # its edges are ragged too
specks, _ = nd.label(filled)
filled = (filled & (np.bincount(specks.ravel()) > 400)[specks]).astype(np.float32)
trails = np.where(hidden, soft(filled, .6), np.minimum(b / 204, 1) * blue)
reach = 95 + 25 * np.maximum(down, 0) - 35 * np.maximum(-down, 0)
shade = .18 + .82 * smooth(0, 1, (dist - edge) / reach)
shade = shade * (1 - .85 * R['cast'](disc, 8, 20, 9) * (1 - disc))
outside = np.clip(dist - edge + .5, 0, 1)
notice = nd.maximum_filter(R['notice'].astype(np.float32), 5)
alpha = outside * (1 - np.clip(notice, 0, 1))


def sized(a, w, h):
    return np.asarray(Image.fromarray(a.astype(np.float32)).resize((w, h), Image.BOX if w < W * .5 else Image.LANCZOS))


def grey(a):
    return Image.fromarray((np.clip(a, 0, 1) * 255 + .5).astype(np.uint8))


Image.merge('LA', (grey(sized(trails * shade, 3200, 1372)), grey(sized(alpha, 3200, 1372)))).save(os.path.join(OUT, 'fond.png'), optimize=True)

# --- Which way each point of the reliefs faces ---
t = np.clip(nd.distance_transform_edt(every) / 15, 0, 1)
v, u = np.gradient(soft(15 * np.sqrt(1 - (1 - t) ** 2), 1.6) * every)
nz = 1 / np.sqrt(1 + u * u + v * v)
nx, ny = -u * nz, -v * nz
for x, y, q in PLANETS:
    px, py = (xx - x) / q, (yy - y) / q
    inside = (px * px + py * py < 1) & ~every
    nx, ny = np.where(inside, px, nx), np.where(inside, py, ny)
    nz = np.where(inside, np.sqrt(np.clip(1 - px * px - py * py, 0, 1)), nz)
inward = np.where(xx < W / 2, 1, -1).astype(np.float32)
pic = np.clip(art * R['gain'][..., None] + R['add'], 0, 255) / 255
colour = art / 255


def lit(ink, lx, ly, lz):
    lam = np.clip(nx * lx * inward + ny * ly + nz * lz - .06, 0, None) / .94
    return ink * lam[..., None] * 1.2 + (np.clip(lam, 0, 1) ** 9 * .28 * (ink.max(2) > .15))[..., None]


SIDES = {'cote': (.88, 0, .42), 'bas': (.12, .86, .42), 'haut': (.12, -.86, .42)}
lights = {k: lit(colour, *d) for k, d in SIDES.items()}

# --- The pieces' picture: tall ones first, row by row ---
SHEET = 2048
rows = []


class Packer:
    def __init__(self):
        self.x = self.y = self.tall = 0

    def place(self, w, h):
        if self.x + w + 2 > SHEET:
            self.x, self.y, self.tall = 0, self.y + self.tall + 2, 0
        at = (self.x, self.y)
        self.x += w + 2
        self.tall = max(self.tall, h)
        return at


packer = Packer()
cells = []


def resize(a, box, w, h):
    return np.asarray(Image.fromarray(a.astype(np.float32)).resize((w, h), Image.LANCZOS if w > (box[2] - box[0]) * .6 else Image.BOX, box))


def limbs_of(kind, mask, q):
    """What moves of a creature: from, to (in the drawing), how wide, which way it beats, how much."""
    x0, y0, x1, y1 = q
    w, h = x1 - x0, y1 - y0
    at = lambda x, y: (x0 + x * w, y0 + y * h)
    found = []
    if kind in (FLY, TAILED, FAMILY):
        ink = mask & ((g > 90) & (g > r * 1.4) & (g > b * 1.4) if kind == FLY else (r > 90) & (g < r * .35) & (b < r * .35))
        ink = nd.binary_closing(ink, ball(2))
        marks, k = nd.label(ink)
        area = np.bincount(marks.ravel())
        area[0] = 0
        least = area.max() * (.30 if kind != FAMILY else .10)
        for i in np.argsort(-area)[:12]:
            if area[i] < least or (kind != FAMILY and len(found) == 2):
                break
            py, px = np.nonzero(marks == i)
            rest = mask & ~nd.binary_dilation(marks == i, iterations=2) & (np.hypot(xx - px.mean(), yy - py.mean()) < 1.3 * np.sqrt(area[i]) + 40)
            ry, rx = np.nonzero(rest & ~ink)
            cx, cy = rx.mean(), ry.mean()
            far = np.hypot(px - cx, py - cy)
            tip = np.argmax(far)
            near = far <= np.percentile(far, 6)
            a, z = (px[near].mean(), py[near].mean()), (px[tip], py[tip])
            turn = 1 if (z[0] - a[0]) * 1 >= 0 else -1
            found.append((*a, *z, .55, turn, .26 if kind == FLY else .15, 0))
    if kind == TAILED:                                      # its tail, from the wings to the far end
        ax, ay = np.mean([f[0] for f in found]), np.mean([f[1] for f in found])
        yellow = mask & (r > 150) & (g > 130)
        py, px = np.nonzero(yellow)
        up = py < ay
        far = np.hypot(px - ax, py - ay) * up
        z = np.argmax(far)
        found.append((ax + (px[z] - ax) * .25, ay + (py[z] - ay) * .25, px[z], py[z], 3.0, 1, .11, 1))
    if kind == SCORPION:
        found += [(*at(.86, .42), *at(.50, .02), 1.2, 1, .13, 1), (*at(.34, .55), *at(.02, .85), .5, 1, .10, 2), (*at(.60, .66), *at(.28, .98), .45, -1, .09, 2)]
    if kind == CRAB:
        found += [(*at(.38, .50), *at(.02, .62), .55, 1, .13, 0), (*at(.62, .50), *at(.98, .62), .55, -1, .13, 3),
                  (*at(.40, .40), *at(.10, .06), .45, 1, .10, 3), (*at(.60, .40), *at(.90, .06), .45, -1, .10, 0)]
    return found


pieces, limbs, eyes = [], [], []
order = sorted(range(len(CREATURES)), key=lambda c: CREATURES[c][1][1] - CREATURES[c][1][3])
where = {}
boxes = [(q[0] - PAD, q[1] - PAD, q[2] + PAD, q[3] + PAD) for _, q, _ in CREATURES]
moons = []
rings = nd.binary_dilation(beast & ~every & (sizes[lab] > 250), iterations=1)
for x, y, q in PLANETS:
    wide = 1.75 if q < 55 else 1.0                          # with a ring
    moons.append((x - q * wide - 4, max(0, y - q * 1.1 - 4), x + q * wide + 4, y + q * 1.1 + 4))
tall = [(box[3] - box[1], 0, c) for c, box in enumerate(boxes)] + [(box[3] - box[1], 1, c) for c, box in enumerate(moons)]
parts = []


def put(at, rgb, a):
    h, w = a.shape
    parts.append((at, np.dstack([np.clip(rgb, 0, 1), np.clip(a, 0, 1)])))


def pad(a):
    return np.pad(a, 40)


for _, moon, c in sorted(tall, reverse=True):
    box = (moons if moon else boxes)[c]
    x0, y0, x1, y1 = box
    w, h = round((x1 - x0) * FINE), round((y1 - y0) * FINE)
    src = tuple(v + 40 for v in box)
    if moon:
        a = np.maximum(disc, rings * (np.hypot(xx - PLANETS[c][0], yy - PLANETS[c][1]) < PLANETS[c][2] * 2)) * (1 - every)
    else:
        a = np.clip(soft(masks[c], .8) * 1.5 - .25, 0, 1)
    small = np.clip(resize(pad(a), src, w, h), 0, 1)
    over = np.dstack([resize(pad(pic[..., k] * a), src, w, h) for k in range(3)])
    at = packer.place(w, h)
    put(at, over / np.maximum(small, 1e-3)[..., None], small)
    where[moon, c] = (*at, w, h)
for c, box in enumerate(boxes):
    x0, y0, x1, y1 = box
    w, h = round((x1 - x0) * ROUGH), round((y1 - y0) * ROUGH)
    src = tuple(v + 40 for v in box)
    a = np.clip(soft(masks[c], .8) * 1.5 - .25, 0, 1)
    at = packer.place(w * 4 + 6, h)
    where['rough', c] = (*at, w, h)
    for k, name in enumerate(SIDES):
        put((at[0] + k * (w + 2), at[1]), np.dstack([resize(pad(lights[name][..., i] * a), src, w, h) for i in range(3)]), np.ones((h, w)))
    shadow = resize(pad(soft(masks[c], 5)), src, w, h)
    rim = np.minimum(np.minimum(np.arange(w), np.arange(w)[::-1])[None], np.minimum(np.arange(h), np.arange(h)[::-1])[:, None])
    put((at[0] + 3 * (w + 2), at[1]), np.zeros((h, w, 3)), shadow * np.clip(rim / 3, 0, 1))
# A big star, eight points, to add.
STAR = 96
y, x = (np.mgrid[0:STAR, 0:STAR] + .5) / STAR * 2 - 1
d = np.hypot(x, y)
ray = lambda p, q, long, thin: np.clip(1 - np.abs(p) / long, 0, 1) ** 1.5 * np.exp(-(q / thin / np.clip(1.15 - np.abs(p) / long, .05, 2)) ** 2)
star = ray(y, x, .97, .055) + ray(x, y, .80, .055) + .7 * ray(x + y, x - y, .62, .06) + .7 * ray(x - y, x + y, .62, .06) + .8 * np.exp(-(d / .11) ** 2) + .20 * np.exp(-(d / .34) ** 2) * (d < .95)
at = packer.place(STAR, STAR)
put(at, np.repeat(np.clip(star, 0, 1)[..., None], 3, 2), np.ones((STAR, STAR)))
star_at = at
sheet = np.zeros((packer.y + packer.tall, SHEET, 4), np.float32)
for (px, py), a in parts:
    sheet[py:py + a.shape[0], px:px + a.shape[1]] = a
Image.fromarray((sheet * 255 + .5).astype(np.uint8)).save(os.path.join(OUT, 'pieces.png'), optimize=True)
print('pieces.png', sheet.shape)

# --- The big stars' places ---
marks, k = nd.label((art.min(2) > 110) & ~nd.binary_dilation(every, ball(6)) & (disc == 0) & (yy < 1712) & (dist > edge))
stars = []
for i, s in enumerate(nd.find_objects(marks)):
    w, h = s[1].stop - s[1].start, s[0].stop - s[0].start
    if min(w, h) > 26 and max(w, h) < 110:
        stars.append(((s[1].start + s[1].stop) / 2, (s[0].start + s[0].stop) / 2, max(w, h) / 2))
print(len(stars), 'big stars')

# --- What the light of the screen does to what stays: the walls, the planets, the trails ---
gy, gx = np.gradient(dist)
size = np.maximum(np.hypot(gx, gy), 1e-3)
gx, gy = gx / size, gy / size            # away from the screen
WALL = R['WALL']
walls = np.clip(edge + .5 - dist, 0, 1) * np.clip(dist / 3, 0, 1) * (1 - .8 * smooth(WALL * .7, edge, dist))
stay = np.maximum(disc, rings)
night = np.clip(colour + .10 * disc[..., None], 0, 1)
for name, facing in (('cote', np.abs(gx)), ('bas', np.clip(-gy, 0, 1)), ('haut', np.clip(gy, 0, 1))):
    all_ = lit(night, *SIDES[name]) * stay[..., None] + (walls * (.05 + .40 * facing))[..., None]
    all_ = all_ + (trails * shade * outside * (1 - stay) * .5)[..., None] * np.array((.25, .30, 1))
    small = np.dstack([np.clip(sized(all_[..., c], 1600, 686), 0, 1) for c in range(3)])
    Image.fromarray((small * 255 + .5).astype(np.uint8)).save(os.path.join(OUT, f'cadre-{name}.png'), optimize=True)

# --- The list ---
f1 = lambda v: f'{v:.1f}f'
text = ['// Made by tools/living_galaga.py: the pieces of Galaga\'s living bezel. Places in the',
        '// drawing at half its size, cells in pieces.png.', '#pragma once', '', '#include "galaga_bezel.h"', '',
        'namespace ae::galaga_pieces {', '', 'inline constexpr GalagaBezel::Limb kLimbs[] = {']
count = 0
for c, (kind, q, squad) in enumerate(CREATURES):
    own = limbs_of(kind, masks[c], q)
    for a in own:
        text.append('    {' + ', '.join([f1(v) for v in a[:4]] + [f'{a[4]:.2f}f', f'{a[5]:.1f}f', f'{a[6]:.2f}f', str(a[7])]) + '},')
    seen = []
    if kind == CRAB:
        marks, _ = nd.label((r > 100) & (g < r * .45) & (b < r * .45) & masks[c])
        spots = [(np.count_nonzero(marks[s] == i + 1), (s[1].start + s[1].stop) / 2, (s[0].start + s[0].stop) / 2) for i, s in enumerate(nd.find_objects(marks))]
        spots = sorted([s for s in spots if s[0] > 25], key=lambda s: s[2] - .02 * s[0])[:2]
        seen = [(s[1], s[2]) for s in spots]
    seen = (seen + [(0, 0), (0, 0)])[:2]
    pieces.append((kind, squad, boxes[c], where[0, c], where['rough', c], count, len(own), seen))
    count += len(own)
text += ['};', '', 'inline constexpr GalagaBezel::Piece kPieces[] = {']
for kind, squad, box, fine, rough, first, much, seen in pieces:
    text.append(f'    {{{kind}, {squad}, {{{", ".join(f1(v) for v in (box[0], box[1], box[2] - box[0], box[3] - box[1]))}}}, {{{", ".join(f1(v) for v in fine)}}}, '
                f'{{{", ".join(f1(v) for v in rough)}}}, {first}, {much}, {{{{{{{f1(seen[0][0])}, {f1(seen[0][1])}}}, {{{f1(seen[1][0])}, {f1(seen[1][1])}}}}}}}}},')
text += ['};', '', 'struct Moon {', '    float x, y, radius;', '    GalagaBezel::Cell box, cell;', '};', 'inline constexpr Moon kMoons[] = {']
for c, (x, y, q) in enumerate(PLANETS):
    box = moons[c]
    text.append(f'    {{{f1(x)}, {f1(y)}, {f1(q)}, {{{", ".join(f1(v) for v in (box[0], box[1], box[2] - box[0], box[3] - box[1]))}}}, {{{", ".join(f1(v) for v in where[1, c])}}}}},')
text += ['};', '', '// The big stars: place, half their size.', 'struct BigStar {', '    float x, y, size;', '};', 'inline constexpr BigStar kBigStars[] = {']
text += [f'    {{{f1(x)}, {f1(y)}, {f1(q)}}},' for x, y, q in stars]
text += ['};', f'inline constexpr GalagaBezel::Cell kStarCell{{{f1(star_at[0])}, {f1(star_at[1])}, {f1(STAR)}, {f1(STAR)}}};', '', '} // namespace ae::galaga_pieces', '']
with open(HEADER, 'w') as f:
    f.write('\n'.join(text))
