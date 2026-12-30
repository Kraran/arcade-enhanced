#!/usr/bin/env python3
"""What Scramble's 21:9 bezel needs to come alive (src/core/scramble_bezel.h): what
the light of the screen does to its reliefs, from the side, from below and from
above, what of its paint may glow, and the walls of the recess (they mirror what
shines near the edges of the game).

    living_scramble.py flat_bezel.png out_folder

The first is the flat drawing relief_scramble.py works on; that script gives the
shapes here too. Writes cadre-{cote,bas,haut,lueur,parois}.png in out_folder
(artwork/scramble_hd). Needs numpy, scipy and Pillow.
"""
import os
import sys
import numpy as np
from PIL import Image
from scipy import ndimage as nd
import relief_scramble as R

if len(sys.argv) != 3:
    sys.exit(__doc__)
FLAT, OUT = sys.argv[1:3]
SMALL = (2348, 1006)                # a third of the drawing: light is soft
os.makedirs(OUT, exist_ok=True)
W, H, GLASS, RIM, soft = R.W, R.H, R.GLASS, R.RIM, R.soft
half = np.asarray(Image.open(FLAT).convert('RGBA').resize((W, H), Image.LANCZOS)).astype(np.float32)
alpha = half[..., 3] / 255
paint = half[..., :3] / 255 * alpha[..., None]
hole = alpha < .5
yy, xx = np.mgrid[0:H, 0:W].astype(np.float32)

# --- The roundness of what stands out: which way each point faces ---
gx, gy, body = (np.zeros((H, W), np.float32) for _ in range(3))
for cut, round_, bulge, _, mask in [(True, max(t) * 1.1, .8, .45, R.tube(p, t)) for t, p in R.TENTACLES] + [(*t[:4], R.outline(t[4])) for t in R.THINGS]:
    ys, xs = np.where(mask)
    s = np.s_[max(0, ys.min() - 60):ys.max() + 60, max(0, xs.min() - 60):xs.max() + 60]
    m = mask[s]
    k = soft(m, 1.2)
    whole = np.pad(m | hole[s] if cut else m, 1, constant_values=cut)
    t = np.clip(nd.distance_transform_edt(whole)[1:-1, 1:-1] / round_, 0, 1)
    v, u = np.gradient(nd.gaussian_filter(round_ * np.sqrt(1 - (1 - t) ** 2), max(1.5, round_ / 10)))
    gx[s] = gx[s] * (1 - k) + 1.5 * bulge * u * k
    gy[s] = gy[s] * (1 - k) + 1.5 * bulge * v * k
    body[s] = np.maximum(body[s], k)
nz = 1 / np.sqrt(1 + gx * gx + gy * gy)
nx, ny = -gx * nz, -gy * nz

inward = np.where(xx < (GLASS[0] + GLASS[2]) / 2, 1, -1).astype(np.float32)
on_glass = (xx >= GLASS[0]) & (xx < GLASS[2]) & (yy >= GLASS[1]) & (yy < GLASS[3])
sides = np.stack([(GLASS[1] - yy) / (GLASS[1] - RIM[1]), (yy - GLASS[3]) / (RIM[3] - GLASS[3]),
                  (GLASS[0] - xx) / (GLASS[0] - RIM[0]), (xx - GLASS[2]) / (RIM[2] - GLASS[2])])
near, wall = np.clip(sides.max(0), 0, 1), sides.argmax(0)   # top, bottom, left, right


def write(pic, name):
    small = np.dstack([np.asarray(Image.fromarray(pic[..., c].astype(np.float32)).resize(SMALL, Image.BOX)) for c in range(3)])
    Image.fromarray((np.clip(small, 0, 1) * 255 + .5).astype(np.uint8)).save(os.path.join(OUT, f'cadre-{name}.png'), optimize=True)


# --- What the light of the screen does ---
for name, lx, ly, lz, faces in (('cote', .88, 0, .36, (2, 3)), ('bas', .10, .88, .36, (0,)), ('haut', .28, -.84, .36, (1,))):
    lam = np.clip(nx * lx * inward + ny * ly + nz * lz - .10, 0, None) / .90
    shine = np.clip(lam, 0, 1) ** 8 * body * (.25 + .75 * (paint.max(2) > .3))
    pic = paint * lam[..., None] * 1.35 + shine[..., None] * np.array((.55, .58, .62), np.float32)
    lit = (.06 + .34 * np.isin(wall, faces)) * (1 - .5 * near)     # the walls that face it, the most by the screen
    pic = pic + ((1 - alpha) * lit)[..., None]
    write(np.where(on_glass[..., None], 0, pic), name)

# --- What may glow: the bright paint, but the card with the rules ---
most, least = paint.max(2), paint.min(2)
amount = R.smooth(.45, .75, most) * (1 - .45 * R.smooth(.5, .8, least))
amount[855:1158, 985:1230] = 0
amount = nd.gaussian_filter(amount, .7)
# Half its own colour, half white: the light's shows on all of them.
write(np.where(on_glass[..., None], 0, (.45 * paint + .55 * most[..., None]) * amount[..., None]), 'lueur')

# --- The walls of the recess, without what passes in front of them ---
inside = (xx >= RIM[0] - 6) & (xx < RIM[2] + 6) & (yy >= RIM[1] - 6) & (yy < RIM[3] + 6) & ~on_glass
walls = (1 - alpha) * inside * (1 - .6 * R.smooth(.80, 1, near))
small = np.asarray(Image.fromarray(walls.astype(np.float32)).resize(SMALL, Image.BOX))
Image.fromarray((np.clip(small, 0, 1) * 255 + .5).astype(np.uint8)).convert('RGB').save(os.path.join(OUT, 'cadre-parois.png'), optimize=True)
