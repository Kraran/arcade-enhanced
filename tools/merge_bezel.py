"""Merge an original bezel (with its transparent screen hole) into a wider
version of it made by an image AI, whose centre was redrawn.

usage: python merge_bezel.py original.png widened.jpg out.png [out_width]
The original is scaled to the widened picture's height and centred. On
each side, the join follows a seam through the darkest pixels of both
pictures (dynamic programming, like seam carving), so no planet or star
is cut in half, then is softened over a few pixels.
Prints the placement of the original in the output (for the .lay file).
"""
import sys
import numpy as np
from PIL import Image, ImageFilter

orig = Image.open(sys.argv[1]).convert("RGBA")
wide = Image.open(sys.argv[2]).convert("RGB")
out_w = int(sys.argv[4]) if len(sys.argv) > 4 else 4096
W = out_w
H = int(round(wide.height * W / wide.width))
wide = wide.resize((W, H), Image.LANCZOS)
ow = int(round(orig.width * H / orig.height))
orig = orig.resize((ow, H), Image.LANCZOS)
bx = (W - ow) // 2

o = np.asarray(orig, dtype=np.float32) / 255.0
w = np.asarray(wide, dtype=np.float32) / 255.0
alpha = o[..., 3]
# Columns of the original that hold art on every row (left of the hole).
# The screen hole: transparent columns across the middle row.
clear = np.where(alpha[H // 2] < 0.5)[0]
clear = clear[(clear > ow // 10) & (clear < ow - ow // 10)]
hole_l, hole_r = int(clear.min()), int(clear.max()) + 1
lum_o = o[..., :3].mean(axis=2)
lum_w = w[:, bx:bx + ow].mean(axis=2)
# Stay clear of anything drawn in either picture: what is kept on each side
# then never touches the seam (nor what the other picture keeps).
lum = np.maximum(lum_o, lum_w)
r = max(3, W // 400) | 1
near = np.asarray(Image.fromarray((lum * 255).astype(np.uint8)).filter(ImageFilter.MaxFilter(r)), dtype=np.float32) / 255.0
cost = lum + 0.3 * near + 0.02


def seam(c0, c1, reach=3):
    """Cheapest top-to-bottom path within columns c0..c1-1 (moves of up to
    `reach` pixels a row, the longer ones a little dearer)."""
    c = cost[:, c0:c1].copy()
    n = c.shape[1]
    back = np.zeros(c.shape, dtype=np.int8)
    for y in range(1, H):
        prev = c[y - 1]
        cand = []
        for d in range(-reach, reach + 1):
            sh = np.full(n, np.inf, np.float32)
            if d < 0:
                sh[-d:] = prev[:d]
            elif d > 0:
                sh[:-d] = prev[d:]
            else:
                sh[:] = prev
            cand.append(sh + 0.01 * abs(d))
        cand = np.stack(cand)
        k = np.argmin(cand, axis=0)
        back[y] = k - reach
        c[y] += cand[k, np.arange(n)]
    x = int(np.argmin(c[-1]))
    path = np.zeros(H, dtype=np.int32)
    for y in range(H - 1, -1, -1):
        path[y] = x + c0
        x = min(max(x + int(back[y, x]), 0), n - 1)
    return path


m = int(0.04 * ow)
left = seam(m, hole_l - m)
right = seam(hole_r + m, ow - m)

# Weight of the original per pixel: 1 between the seams, softened over a
# few pixels.
feather = max(3, W // 1000)
xs = np.arange(ow)[None, :]
wl = np.clip((xs - left[:, None]) / feather + 0.5, 0, 1)
wr = np.clip((right[:, None] - xs) / feather + 0.5, 0, 1)
k = np.minimum(wl, wr)[..., None]

out = np.concatenate([w, np.ones((H, W, 1), np.float32)], axis=2)
region = out[:, bx:bx + ow]
a = alpha[..., None]
# Straight alpha: where the original is see-through (its screen opening and
# the soft edge around it), the colour must still be the original's, made
# black so that filtering never brings back the widened picture's own
# centre as a pale ring around the screen.
orgb = np.where(a > 0, o[..., :3], 0.0)
region[..., :3] = region[..., :3] * (1 - k) + orgb * k
region[..., 3:4] = 1 - k * (1 - a)
Image.fromarray((np.clip(out, 0, 1) * 255 + 0.5).astype(np.uint8), "RGBA").save(sys.argv[3], optimize=True)
print(f"output {W}x{H}; original at x {bx}, width {ow}")
print(f"seam left x {bx + left.min()}-{bx + left.max()}, right x {bx + right.min()}-{bx + right.max()}, cost {cost[np.arange(H), left].sum():.1f} / {cost[np.arange(H), right].sum():.1f}")
