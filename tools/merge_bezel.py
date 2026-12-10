"""Merge an original bezel (with its transparent screen hole) into a wider
version of it made by an image AI, whose centre was redrawn.

usage: python merge_bezel.py original.png widened.jpg out.png [out_width]
                             [--hole X,Y,W,H,R] [--rim WIDTH,GREY]
                             [--surround X,Y,W,H,R]
The original is scaled to the widened picture's height and centred. On
each side, the join follows a seam through the darkest pixels of both
pictures (dynamic programming, like seam carving), so no planet or star
is cut in half, then is softened over a few pixels.
Prints the placement of the original in the output (for the .lay file).

--hole cuts a new screen opening, a rounded rectangle given in the
original's pixels (corner radius R), to hug the game picture; the rest of
the old opening becomes black bezel. --rim draws a thin grey line, of that
width in the original's pixels, around the new opening, so its rounded
corners show against a black game. --surround blackens a rounded rectangle
around the opening (original's pixels, corner radius R): where the black
around the screen meets the art, the join gets round corners.
"""
import sys
import numpy as np
from PIL import Image, ImageFilter

args = [a for a in sys.argv[1:] if not a.startswith("--")]
opts = {}
for i, a in enumerate(sys.argv):
    if a.startswith("--"):
        name, _, v = a[2:].partition("=")
        if not v:
            v = sys.argv[i + 1]
            args.remove(v)
        opts[name] = [float(x) for x in v.split(",")]
hole = opts.get("hole")
rim = opts.get("rim")
surround = opts.get("surround")
orig = Image.open(args[0]).convert("RGBA")
wide = Image.open(args[1]).convert("RGB")
out_w = int(args[3]) if len(args) > 3 else 4096
orig_w0 = orig.width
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
def rounded_sd(x, y, w, h, r):
    """Signed distance (output pixels) to a rounded rectangle, negative inside."""
    yy, xx = np.mgrid[0:H, 0:W].astype(np.float32) + 0.5
    qx = np.abs(xx - (x + w / 2)) - (w / 2 - r)
    qy = np.abs(yy - (y + h / 2)) - (h / 2 - r)
    return np.hypot(np.maximum(qx, 0), np.maximum(qy, 0)) + np.minimum(np.maximum(qx, qy), 0) - r


if surround:
    # Black inside the rounded rectangle, the art outside; the opening
    # keeps its transparency.
    f = ow / orig_w0
    sd2 = rounded_sd(surround[0] * f + bx, surround[1] * f, surround[2] * f, surround[3] * f, surround[4] * f)
    inside = np.clip(0.5 - sd2 / max(1.5, W / 1500), 0, 1)[..., None]
    out[..., :3] *= 1 - inside
if hole:
    # The new opening, in output pixels: see-through inside, bezel outside,
    # with a soft edge of a few pixels. The added bezel is black.
    f = ow / orig_w0
    hx, hy, hw, hh, hr = hole[0] * f + bx, hole[1] * f, hole[2] * f, hole[3] * f, hole[4] * f
    yy, xx = np.mgrid[0:H, 0:W].astype(np.float32) + 0.5
    cx, cy = hx + hw / 2, hy + hh / 2
    qx = np.abs(xx - cx) - (hw / 2 - hr)
    qy = np.abs(yy - cy) - (hh / 2 - hr)
    sd = np.hypot(np.maximum(qx, 0), np.maximum(qy, 0)) + np.minimum(np.maximum(qx, qy), 0) - hr
    soft = max(1.5, W / 1500)
    edge = np.clip(sd / soft + 0.5, 0, 1)[..., None]
    old = out[..., 3:4]
    new = np.maximum(old, edge)
    out[..., :3] = np.where(new > 0, out[..., :3] * old / np.maximum(new, 1e-6), 0.0)
    out[..., 3:4] = new
    if rim:
        # A line just outside the opening, soft on both sides.
        rw = rim[0] * f
        grey = rim[1] / 255.0
        line = (np.clip(sd / soft + 0.5, 0, 1) * np.clip((rw - sd) / soft + 0.5, 0, 1))[..., None]
        out[..., :3] = out[..., :3] * (1 - line) + grey * line
        out[..., 3:4] = np.maximum(out[..., 3:4], line)
    print(f"opening {hole[0]:.0f},{hole[1]:.0f} {hole[2]:.0f}x{hole[3]:.0f} radius {hole[4]:.0f} (original pixels)")
Image.fromarray((np.clip(out, 0, 1) * 255 + 0.5).astype(np.uint8), "RGBA").save(args[2], optimize=True)
print(f"output {W}x{H}; original at x {bx}, width {ow}")
print(f"seam left x {bx + left.min()}-{bx + left.max()}, right x {bx + right.min()}-{bx + right.max()}, cost {cost[np.arange(H), left].sum():.1f} / {cost[np.arange(H), right].sum():.1f}")
