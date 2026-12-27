#!/usr/bin/env python3
"""Gives Donkey Kong's flat 21:9 bezel some depth: the coloured stripes go down in
steps towards the screen, set at the bottom of a black recess, and the medallions,
the characters and the scaffolds come out in relief.

    relief_dkong.py flat_bezel.png dkong_bezel_21x9.png

Run it on the flat drawing (dkong_bezel_21x9.png before this tool was added, in the
repository's history), never on its own result. artwork/dkong/default.lay places the
game inside the recess, at 94 % of its old size.
Needs numpy, scipy and Pillow.

The light is worked out at half the picture's size, as a gain and an addition for
each point, then applied to the full drawing: its lines stay as sharp as before.
"""
import sys
import numpy as np
from PIL import Image, ImageDraw
from scipy import ndimage as nd

if len(sys.argv) != 3:
    sys.exit(__doc__)
BEZEL, OUT = sys.argv[1:3]
FULL = (8000, 3429)
W, H = 4000, 1715                   # working size: all the lengths below are in its pixels
OPENING = [(1304, 247), (2691, 247), (2612, 1472), (1387, 1472)]  # without what reaches into it
WALL = 46                           # width of the recess's walls
BADGES = [(1236, 249, 124), (2753, 249, 124), (1351, 1513, 186), (2642, 1513, 186)]  # x, y, radius
RING = (1100, 2895)                 # the striped frame, between the scaffolds
PUFF = (2673, 524, 21)              # the puff of smoke astride the opening's edge
THIN = 6.5                          # what is thinner (movement lines) stays flat
ROUND = 24.0                        # how far the relief's edges are rounded
STEP = 20                           # reach of a step's shadow

flat = Image.open(BEZEL).convert('RGBA')
if flat.size != FULL:
    sys.exit(f'{BEZEL}: expected {FULL[0]} x {FULL[1]}, got {flat.size[0]} x {flat.size[1]}')
half = np.asarray(flat.resize((W, H), Image.LANCZOS)).astype(np.float32)
art, alpha = half[..., :3], half[..., 3] / 255
yy, xx = np.mgrid[0:H, 0:W].astype(np.float32) + .5


def smooth(a, b, v):
    t = np.clip((v - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def blur(m, r):
    m = m.astype(np.float32)
    if r < 5:
        return nd.gaussian_filter(m, r)
    s = np.asarray(Image.fromarray(m).resize((W // 4, H // 4), Image.BOX))
    return np.asarray(Image.fromarray(nd.gaussian_filter(s, r / 4)).resize((W, H), Image.BICUBIC))


def cast(m, dx, dy, r):
    """The shadow of a shape, moved away from the light (above, on the left)."""
    b = np.zeros((H, W), np.float32)
    b[dy:, dx:] = m[:H - dy, :W - dx]
    return np.clip(blur(b, r), 0, 1)


def outline(inset, r):
    """Signed distance to the opening moved inwards, corners rounded; negative inside."""
    im = Image.new('L', (W, H))
    c, k = np.mean(OPENING, 0), inset + r
    ImageDraw.Draw(im).polygon([(x + np.sign(c[0] - x) * k, y + np.sign(c[1] - y) * k) for x, y in OPENING], fill=255)
    m = np.asarray(im) > 0
    return (nd.distance_transform_edt(~m) - nd.distance_transform_edt(m)).astype(np.float32) - r


def direction(d, r):
    gy, gx = np.gradient(blur(d, r))
    ln = np.maximum(np.hypot(gx, gy), 1e-3)
    return gx / ln, gy / ln


rim, glass = outline(0, 110), outline(WALL, 80)

# --- What comes out of the drawing: medallions, characters, scaffolds ---
badge = np.min([np.hypot(xx - x, yy - y) - r for x, y, r in BADGES], 0)
opaque = alpha > .5
r_, g_, b_ = art[..., 0], art[..., 1], art[..., 2]
orange = (r_ > 215) & (g_ > 110) & (g_ < 195) & (b_ < 100)
ring = (xx > RING[0]) & (xx < RING[1])
dark = opaque & (art.max(2) < 165) & (badge > 3) & (nd.minimum_filter(alpha, 9) > .9)
things = nd.binary_fill_holes(dark) & ring
things |= np.hypot(xx - PUFF[0], yy - PUFF[1]) < PUFF[2]
things |= nd.binary_opening(~orange, np.ones((2, 2))) & ~ring
pieces, n = nd.label(things)
depth = nd.distance_transform_edt(np.pad(things, 1))[1:-1, 1:-1].astype(np.float32)
thick = nd.maximum(depth, pieces, np.arange(n + 1))
thick[0] = 0
things = (thick > THIN)[pieces]


# --- The stripes: each white one is the nose of a step ---
def steps():
    white = art.min(2) > 200
    red = (r_ > 170) & (g_ < 60) & (b_ < 70)
    label = nd.label(orange)[0]
    field = label == label[20, 20]              # the orange around the frame, the highest level
    free = opaque & ~nd.binary_dilation(things, iterations=5) & (badge > 5) & (white | red | orange)
    idx = nd.distance_transform_edt(~free, return_distances=False, return_indices=True)
    high = (white | field)[idx[0], idx[1]]      # the stripes, carried on under the characters
    field = field[idx[0], idx[1]]
    ux, uy = direction(rim, 8)

    def at(k):                                  # k pixels further out
        return high[np.clip(yy + uy * k, 0, H - 1).astype(int), np.clip(xx + ux * k, 0, W - 1).astype(int)]

    foot, nose = np.zeros((H, W), np.float32), np.zeros((H, W), np.float32)
    for k in range(STEP, 0, -1):
        foot = np.where(~high & at(k), 1 - (k - 1) / STEP, foot)
    for k in range(5, 0, -1):
        nose = np.where(high & ~field & ~at(-k), 1 - (k - 1) / 5, nose)
    foot, nose = nd.gaussian_filter(foot, .9), nd.gaussian_filter(nose, .9)     # no jagged edges
    face = np.clip(-(.42 * ux + .80 * uy), -1, 1)       # > 0: the riser is in the shadow
    shadow = foot ** .7 * np.where(face > 0, .42 + .38 * face, .36 * (1 + face) + .06)
    riser = .4 * smooth(.70, .78, foot) * np.clip(-face, 0, 1)
    g = (1 - shadow) * np.where(field, 1, .66 + .34 * smooth(0, 190, rim)) * (1 - nose * .30 * np.clip(-face, 0, 1))
    where = (rim > -4) & ~things & (badge > 0)
    return np.where(where, g * (1 - 1.1 * riser), 1), np.where(where, riser, 0)


gain, lit_riser = steps()
add = lit_riser[..., None] * np.array([255, 225, 190], np.float32)

# --- The relief, and its shadow on the stripes and the orange ---
k = blur(things, .9)
disc = np.clip(.5 - badge, 0, 1)
shadow = np.clip(cast(things, 11, 17, 7) * .55 + cast(things, 4, 6, 3) * .25, 0, .75) * (1 - k)
shadow = np.maximum(shadow, np.clip(cast(disc, 16, 26, 12) * .65 + cast(disc, 5, 8, 4) * .3, 0, .85))
t = np.clip(depth / ROUND, 0, 1)
gy, gx = np.gradient(nd.gaussian_filter(ROUND * np.sqrt(1 - (1 - t) ** 2), 2.2))
lit = np.clip((.42 * gx + .62 * gy + .66) / np.sqrt(1 + gx * gx + gy * gy), 0, 1)
gain = gain * (1 - shadow) * (1 - k) + (.45 + .84 * lit) * k
add = add * ((1 - shadow) * (1 - k))[..., None] + ((art.max(2) > 60) * lit ** 9 * 46 * k)[..., None]

for x, y, r in BADGES:              # a lacquered ring, a domed picture under glass
    s = np.s_[max(0, int(y - r - 3)):int(y + r + 3), int(x - r - 3):int(x + r + 3)]
    u, v = (xx[s] - x) / r, (yy[s] - y) / r
    rr = np.hypot(u, v)
    d = np.maximum(rr, .05)
    hw = 23 / r / 1.4
    slope = .9 * np.clip((rr - 1 + hw) / hw, -1, 1)
    lt = np.clip((-(.42 * u + .66 * v) / d * slope + .62) / np.sqrt(1 + slope * slope), 0, 1)
    black = (10 + 120 * lt ** 5 + 24 * lt) * (1 - art[s].min(2) / 255)
    picture = smooth(.80, .77, rr) if r < 150 else smooth(.86, .84, rr)
    dome = np.clip(-.30 * u - .52 * v + .80 * np.sqrt(np.clip(1 - .55 * rr * rr, 0, 1)), 0, 1)
    edge = np.clip(-(.5 * u + .85 * v) / d, 0, 1) * smooth(.62, .82, np.hypot(u + .05, v + .09))
    glint = np.exp(-(((u + .30 + .4 * (v + .5)) / .26) ** 2 + ((v + .52) / .10) ** 2)) * 80
    m = disc[s]
    gain[s] = gain[s] * (1 - m) + m * ((.52 + .60 * dome) * (1 - .45 * edge) * picture + (.5 + .75 * lt) * (1 - picture))
    add[s] = add[s] * (1 - m)[..., None] + (m * (glint * picture + black * (1 - picture)))[..., None]

# --- The recess: from the screen (near 0) to the frame (near 1) ---
nx, ny = direction(glass, 6)
near = np.clip(glass / np.maximum(glass - rim, 1e-3), 0, 1)
# The bottom wall catches the light from above, the top one is in the shadow.
wall = 9 + (104 + 52 * ny + 34 * np.maximum(ny, 0) + 10 * nx) * near ** 1.25
wall *= 1 - .3 * np.exp(-((near - 1) / .06) ** 2)
wall *= 1 - np.clip(cast(alpha, 9, 14, 7) * .75, 0, .75)


# --- The full picture ---
def enlarge(a):
    return np.asarray(Image.fromarray(a.astype(np.float32)).resize(FULL, Image.BILINEAR))


big = np.asarray(flat)
A = big[..., 3].astype(np.float32) / 255
back = (1 - A) * np.clip(.5 + 2 * enlarge(glass), 0, 1)     # the walls, behind the drawing
total = A + back
G, B = enlarge(gain), enlarge(wall)
planes = []
for c, tint in enumerate((1.0, .96, .92)):
    drawn = np.clip(big[..., c] * G + enlarge(add[..., c]), 0, 255)
    light = drawn * A + B * tint * back
    planes.append(Image.fromarray(np.clip(light / np.maximum(total, 1e-3) + .5, 0, 255).astype(np.uint8)))
planes.append(Image.fromarray(np.clip(total * 255 + .5, 0, 255).astype(np.uint8)))
Image.merge('RGBA', planes).save(OUT, optimize=True)
