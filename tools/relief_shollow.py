#!/usr/bin/env python3
"""Gives Satan's Hollow's flat 21:9 bezel some depth: the screen sits at the
bottom of a black recess, and the golden drawings become metal in relief that
throws its shadow on a matt black panel.

    relief_shollow.py flat_bezel.png shollow_bezel_21x9.png

Run it on the flat drawing (made by widen_shollow.py; also the
shollow_bezel_21x9.png before this tool was added, in the repository's history),
never on its own result. It cuts the screen's opening again:
artwork/shollow/default.lay places the game in it, at 96 % of its old size.
Needs numpy, scipy and Pillow.
"""
import sys
import numpy as np
from PIL import Image
from scipy import ndimage as nd

if len(sys.argv) != 3:
    sys.exit(__doc__)
BEZEL, OUT = sys.argv[1:3]
W, H = 7768, 3329
SCREEN = (2904, 358, 1960, 2613)        # the game, as in default.lay: left, top, width, height
WALL_X, WALL_Y = 112, 106               # the recess's walls, as seen from the front

src = Image.open(BEZEL).convert('RGBA')
assert src.size == (W, H), 'the positions above only fit the supplied bezel'
flat = np.asarray(src).astype(np.float32)
flat = flat[..., :3] * (flat[..., 3:] / 255)
flat[240:3090, 2732:5036] = 0           # the old opening, filled in black
yy, xx = np.mgrid[0:H, 0:W].astype(np.float32) + .5
CX, CY = SCREEN[0] + SCREEN[2] / 2, SCREEN[1] + SCREEN[3] / 2


def smooth(a, b, v):
    t = np.clip((v - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def soft(mask, radius):
    """Gaussian blur, on a quarter of the size when it is wide."""
    m = mask.astype(np.float32)
    if radius < 8:
        return nd.gaussian_filter(m, radius)
    small = np.asarray(Image.fromarray(m).resize((W // 4, H // 4), Image.BOX))
    return np.asarray(Image.fromarray(nd.gaussian_filter(small, radius / 4)).resize((W, H), Image.BICUBIC))


def cast(mask, dx, dy, radius):
    """Shadow of a mask, thrown down and to the right."""
    m = np.zeros((H, W), np.float32)
    m[dy:, dx:] = mask[:H - dy, :W - dx]
    return np.clip(soft(m, radius), 0, 1)


def depth(mask):
    return nd.distance_transform_edt(np.pad(mask, 1))[1:-1, 1:-1].astype(np.float32)


def rounded(half_w, half_h, r):
    """Signed distance to a rounded rectangle around the screen's centre."""
    qx, qy = np.abs(xx - CX) - half_w + r, np.abs(yy - CY) - half_h + r
    return np.hypot(np.maximum(qx, 0), np.maximum(qy, 0)) + np.minimum(np.maximum(qx, qy), 0) - r


def dome(d, r):
    """Height of a rounded edge, r wide."""
    return r * np.sqrt(1 - (1 - np.clip(d / r, 0, 1)) ** 2)


# --- The golden drawings: each piece is round, and so is each part between its black lines ---
ink = flat.max(2) > 60
body = nd.binary_fill_holes(nd.binary_closing(ink, np.ones((9, 9))))
height = nd.gaussian_filter(dome(depth(body), 48), 4.4) * .8 + nd.gaussian_filter(dome(depth(ink), 26), 3) * .7
gy, gx = np.gradient(height)
lit = np.clip((.46 * gx + .66 * gy + .62) / np.sqrt(1 + gx * gx + gy * gy), 0, 1)
del height, gx, gy
white = (smooth(120, 235, flat.min(2)) * .7)[..., None]      # the gleams keep their white
gold = flat * (.34 + .80 * lit)[..., None] + (lit ** 10)[..., None] * np.array((80, 72, 60), np.float32)
gold = gold * (1 - white) + flat * white

# --- The panel: matt black, a little lighter at the top, with the drawings' shadow ---
solid = nd.binary_opening(body, np.ones((9, 9)))              # not the thin rays of the stars
shadow = np.clip(cast(solid, 18, 30, 14) * .75 + cast(solid, 8, 12, 6) * .35, 0, .95)
panel = ((17 - 7 * yy / H) * (1 - shadow))[..., None] * np.array((1.02, .97, .95), np.float32)
k = soft(ink, 1)[..., None]
pic = panel * (1 - k) + np.maximum(gold, panel) * k
del gold, panel, shadow

# --- The recess: from the screen (near 0) to the bezel (near 1) ---
glass = rounded(SCREEN[2] / 2, SCREEN[3] / 2, 68)
rim = rounded(SCREEN[2] / 2 + WALL_X, SCREEN[3] / 2 + WALL_Y, 152)
near = np.clip(glass / np.maximum(glass - rim, 1e-3), 0, 1)
gy, gx = np.gradient(nd.gaussian_filter(glass, 4))
n = np.maximum(np.hypot(gx, gy), 1e-3)
nx, ny = gx / n, gy / n
# The bottom wall catches the light from above, the top one is in the shadow.
wall = 7 + (92 + 46 * ny + 30 * np.maximum(ny, 0) + 8 * nx) * near ** 1.25
wall *= 1 - .3 * np.exp(-((near - 1) / .06) ** 2)
edge = np.exp(-((rim - 3) / 3.2) ** 2) * (30 + 46 * np.maximum(ny, 0) + 12 * np.abs(nx))      # the panel's edge
k = np.clip(.5 - rim, 0, 1)[..., None]
pic = wall[..., None] * np.array((1, .95, .90), np.float32) * k + (pic + edge[..., None]) * (1 - k)

# --- The opening: clear, but for the shadow of the recess on the game's edges.
# Under one half: Artwork::opening() takes more for the bezel itself. ---
opening = np.clip(.5 - glass, 0, 1)
shade = np.clip(1 + glass / 60, 0, 1) ** 2 * (.30 + .18 * np.maximum(-ny, 0))
alpha = 1 - opening * (1 - shade)
light = pic * (1 - opening)[..., None] / np.maximum(alpha, 1e-3)[..., None]
# An even pattern, not noise, hides the steps between the near blacks: the file is half the size.
bayer = (np.array(((0, 2), (3, 1)), np.float32) + .5) / 4
dither = np.where(light.max(2) > 60, .5, np.tile(bayer, (H // 2 + 1, W // 2))[:H])[..., None]
light = np.where((alpha > 0)[..., None], light + dither, 0)
out = np.dstack([light, alpha * 255 + .5])
Image.fromarray(np.clip(out, 0, 255).astype(np.uint8)).save(OUT, optimize=True)
