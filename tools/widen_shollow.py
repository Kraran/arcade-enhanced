"""Widens Satan's Hollow's bezel to 21:9: the original is pasted untouched, only the sides are drawn.
usage: python3 tools/widen_shollow.py original.png out.png [scale: 2 = final, 0.5 = quick look]
needs numpy, scipy, pillow, opencv"""
import sys
import numpy as np, cv2
from PIL import Image
from scipy.spatial import cKDTree
from scipy.ndimage import gaussian_filter, gaussian_filter1d, binary_fill_holes
from scipy.interpolate import CubicSpline

SRC, OUT = sys.argv[1:3]
S = float(sys.argv[3]) if len(sys.argv) > 3 else 2.0
PW, PH = 1884, 3329
W, H = int(PW * S), int(PH * S)
BLACK, RED, GOLD, WHITE = 0, 1, 2, 3
PAL = np.array([[0, 0, 0], [113, 11, 0], [224, 191, 0], [255, 255, 255]], np.float32)
rng = np.random.default_rng(1982)
img = np.zeros((H, W), np.uint8)
CX = 1040

def noise(sig):
    s = max(sig * S, .6); k = max(1, int(s / 2))
    n = gaussian_filter(rng.standard_normal((H // k + 2, W // k + 2)).astype(np.float32), s / k)
    n = cv2.resize(n / n.std(), (W, H), interpolation=cv2.INTER_CUBIC)
    return n
N8, N20, N60 = noise(7), noise(20), noise(60)
L = np.array([-.42, -.66, .62]); L /= np.linalg.norm(L)

def spline(pts, n=900):
    p = np.array(pts, float)
    d = np.r_[0, np.cumsum(np.hypot(*np.diff(p[:, :2], axis=0).T) + 1e-6)]
    t = np.linspace(0, d[-1], n)
    return np.stack([CubicSpline(d, p[:, i])(t) if i < 2 else np.interp(t, d, p[:, i]) for i in range(p.shape[1])], 1)

def ellipse(r): 
    r = max(1, int(round(r * S))); return cv2.getStructuringElement(cv2.MORPH_ELLIPSE, (2 * r + 1, 2 * r + 1))

def box(p, r):
    m = r + 40
    x0, y0 = np.floor((p.min(0) - m) * S).astype(int); x1, y1 = np.ceil((p.max(0) + m) * S).astype(int)
    return max(x0, 0), max(y0, 0), min(x1, W), min(y1, H)

def shadow(mask, sl, size, gap):
    """what lies behind: dark red next to the piece, then a black gap"""
    if size:
        dil = cv2.dilate(mask, ellipse(size))
        d = cv2.distanceTransform(255 - mask * 255, cv2.DIST_L2, 5) / S
        a = img[sl]; a[(d < size * (.8 + .16 * N20[sl])) & (dil > 0) & (a >= GOLD)] = RED
    img[sl][cv2.dilate(mask, ellipse(gap)) > 0] = BLACK

def tube(path, line=True, shade=26, gap=7, dashes=True, hi=.945, lo=.30, ribs=0, trim=0):
    """a round gold tube along path (x, y, radius), in the original's manner"""
    p, r = path[:, :2], np.maximum(path[:, 2], .1)
    x0, y0, x1, y1 = box(p, r.max()); 
    if x1 <= x0 or y1 <= y0: return
    m = np.zeros((y1 - y0, x1 - x0), np.uint8)
    for (x, y), q in zip(p, r): cv2.circle(m, (int(x * S - x0), int(y * S - y0)), int(q * S) + 2, 1, -1)
    ys, xs = np.nonzero(m); q = np.stack([(xs + x0 + .5) / S, (ys + y0 + .5) / S], 1)
    _, i = cKDTree(p).query(q, workers=-1)
    t = np.gradient(p, axis=0); t /= np.linalg.norm(t, axis=1)[:, None] + 1e-9
    t = gaussian_filter1d(t, 3, axis=0, mode='nearest')
    nx, ny = -t[i, 1], t[i, 0]; dx, dy = q[:, 0] - p[i, 0], q[:, 1] - p[i, 1]
    v = (dx * nx + dy * ny) / r[i]; along = dx * t[i, 0] + dy * t[i, 1]
    ok = (np.abs(v) <= 1) & (np.abs(along) < np.maximum(3 / S, r[i] * .5 * ((i > 3) & (i < len(p) - 4)) + 1.5))
    ys, xs, i, v, nx, ny = [a[ok] for a in (ys, xs, i, v, nx, ny)]
    m[:] = 0; k = (i >= trim) & (i < len(p) - trim); m[ys[k], xs[k]] = 1   # trim: the ends go on from the piece behind, no shadow there
    sl = (slice(y0, y1), slice(x0, x1)); shadow(m, sl, shade, gap)
    u = np.r_[0, np.cumsum(np.hypot(*np.diff(p, axis=0).T))][i]; R = r[i]
    ln = line and True
    outer, black = 1 - np.clip(6.5 / R, .05, .5), 1 - np.clip(14 / R, .12, .8)
    w = np.clip(v / (black if ln else 1), -1, 1)
    lam = w * (nx * L[0] + ny * L[1]) + np.sqrt(1 - w * w) * L[2]
    n1, n2 = N8[sl][ys, xs], N20[sl][ys, xs]
    lam = lam + .018 * n1 + .03 * n2
    if ribs: lam = lam - .55 * (np.cos(u / R * ribs) > .72)
    c = np.full(len(v), GOLD, np.uint8)
    c[lam < lo] = RED; c[lam > hi] = WHITE
    c[lam < lo - .42] = BLACK
    if dashes:
        # broken engraver's lines that follow the tube
        for k, (at, col, th) in enumerate(((.62, BLACK, .35), (-.60, RED, .25), (.40, RED, .9), (-.36, BLACK, 1.25), (.78, BLACK, .1))):
            s = gaussian_filter1d(rng.standard_normal(int(u.max()) + 50), 13); s /= s.std()
            wd = np.clip(2.6 / R, .012, .12)
            c[(np.abs(v - at - .012 * n1) < wd * np.clip(s[u.astype(int)] - th + .5, 0, 1)) & (s[u.astype(int)] > th) & (R > 12) & (c != WHITE)] = col
    if ln:
        a = np.abs(v); c[a > black] = BLACK; c[a > outer] = GOLD
    img[sl][ys, xs] = c

def blade(poly, shade=22, gap=7, edge=True, bevel=1.0):
    """a flat piece with ground edges (trident, tail's point)"""
    P = np.array(poly, float); x0, y0, x1, y1 = box(P, 5)
    m = np.zeros((y1 - y0, x1 - x0), np.uint8); cv2.fillPoly(m, [np.round(P * S - (x0, y0)).astype(np.int32)], 1)
    sl = (slice(y0, y1), slice(x0, x1)); shadow(m, sl, shade, gap)
    d = cv2.distanceTransform(np.pad(m, 1), cv2.DIST_L2, 5)[1:-1, 1:-1] / S
    g = gaussian_filter(d, 4.5 * S); gy, gx = np.gradient(g * S)
    lam = -(gx * L[0] + gy * L[1]) * bevel + .35 + .03 * N20[sl] + .02 * N8[sl]
    c = np.full(m.shape, GOLD, np.uint8); c[lam < .02] = RED; c[lam > .93] = WHITE
    ridge = (np.hypot(gx, gy) < .30) & (d > 24); c[ridge] = WHITE
    if edge: c[d < 14] = BLACK; c[d < 6.5] = GOLD
    img[sl][m > 0] = c[m > 0]

def membrane(poly, root, r0):
    """a wing's skin: dark red rim, gold heart, jagged white gleam at about r0 from the wrist"""
    P = np.array(poly, float); x0, y0, x1, y1 = box(P, 5)
    m = np.zeros((y1 - y0, x1 - x0), np.uint8); cv2.fillPoly(m, [np.round(P * S - (x0, y0)).astype(np.int32)], 1)
    sl = (slice(y0, y1), slice(x0, x1)); img[sl][m > 0] = RED
    d = cv2.distanceTransform(np.pad(m, 1), cv2.DIST_L2, 5)[1:-1, 1:-1] / S
    g = gaussian_filter(d, 9 * S); n = N20[sl]; n1 = N8[sl]; n6 = N60[sl]
    big = max(g.max(), 1); f = g / big + .035 * n + .05 * n6
    yy, xx = np.mgrid[y0:y1, x0:x1] / S; rad = np.hypot(xx - root[0], yy - root[1])
    ang = np.arctan2(yy - root[1], xx - root[0])
    c = np.full(m.shape, RED, np.uint8)
    c[f > .36] = GOLD
    c[(np.abs(f - .29) < .016) & (n > -.7)] = BLACK
    c[(np.abs(f - .50) < .017) & (n6 + n > .25)] = RED
    jag = 13 * n + 9 * n1 + 13 * np.sin(ang * 37 + n6)
    c[(f > .43) & (np.abs(rad - r0 + jag) < 84 * np.clip(f - .30, 0, .5))] = WHITE
    c[(f > .5) & (np.abs(rad - r0 * 1.32 + jag) < 12) & (n1 > .1)] = RED
    c[d < 15] = BLACK; c[d < 7] = GOLD
    img[sl][m > 0] = c[m > 0]

def claw(p, direction, size):
    d = np.array(direction, float); d /= np.linalg.norm(d); n = np.array([-d[1], d[0]]); p = np.array(p, float)
    tube(spline([(*p, size * .16), (*(p + d * size * .5 + n * size * .05), size * .085), (*(p + d * size), .3)], 200), dashes=False, shade=0, gap=4)

def wing(side):
    X = lambda x, y: (CX + side * x, y)
    W0 = np.array(X(330, 1190))
    tips = [X(610, 470), X(752, 800), X(765, 1135), X(700, 1430), X(520, 1690)]
    bows = [(70, 60), (20, -50), (0, -45), (-10, -35), (-30, 10)]
    bones = []
    for t, b in zip(tips, bows):
        mid = (W0 + t) / 2 + (side * b[0], b[1]); bones.append(spline([(*W0, 25), (*mid, 19), (*t, 11)], 400))
    inner = spline([(*W0, 25), (*X(265, 1450), 19), (*X(238, 1640), 9)], 400); bones.append(inner)
    for k in range(5):
        a, b = bones[k], bones[k + 1]; A, B = a[-14, :2], b[-14, :2]
        mid = (A + B) / 2; pull = [.40, .26, .25, .27, .30][k]; q = mid + (W0 - mid) * pull
        if k == 0: q = q + (side * 8, 60)
        s = np.linspace(0, 1, 80)[:, None]; arc = (1 - s) ** 2 * A + 2 * s * (1 - s) * q + s * s * B
        e = [.52, .52, .52, .53, .5][k]
        membrane(np.vstack([a[:-14, :2], arc, b[:-14, :2][::-1]]), W0, np.linalg.norm(mid + (W0 - mid) * pull * .5 - W0) * .72)
    arm = spline([(*X(20, 1420), 42), (*X(150, 1235), 34), (*W0, 30)], 400)
    for b in (bones[5], bones[4], bones[3], bones[2], bones[1], bones[0]): tube(b, shade=16, gap=5)
    for t, b in zip(tips, bones):
        d = b[-1, :2] - b[-30, :2]; claw(t, d, 120 if t == tips[0] else 92)
        ball(t, 17)
    tube(arm, shade=20); ball(W0, 40); claw(W0 + (-side * 14, -34), (-side * .45, -1), 150)

def ball(c, r):
    x0, y0, x1, y1 = box(np.array([c, c], float), r); yy, xx = np.mgrid[y0:y1, x0:x1] / S
    u, v = (xx - c[0]) / r, (yy - c[1]) / r; q = u * u + v * v; m = (q <= 1).astype(np.uint8)
    sl = (slice(y0, y1), slice(x0, x1)); shadow(m, sl, 0, 5)
    lam = u * L[0] + v * L[1] + np.sqrt(np.clip(1 - q, 0, 1)) * L[2] + .03 * N8[sl]
    co = np.full(m.shape, GOLD, np.uint8); co[lam < .3] = RED; co[lam > .93] = WHITE
    e = np.sqrt(q) * r; co[e > r - 9] = BLACK; co[e > r - 5] = GOLD
    img[sl][m > 0] = co[m > 0]

def curve(*seg):
    """polygon from quadratic pieces: start, (control, end)..."""
    out = [np.array(seg[0], float)[None]]
    for c, e in seg[1:]:
        a = out[-1][-1]; s = np.linspace(0, 1, 60)[1:, None]
        out.append((1 - s) ** 2 * a + 2 * s * (1 - s) * np.array(c, float) + s * s * np.array(e, float))
    return np.vstack(out)

def trident_head():
    for sd in (-1, 1):
        X = lambda x, y: (CX + sd * x, y)
        blade(curve(X(0, 1010), (X(30, 905), X(120, 890)), (X(215, 870), X(205, 700)), (X(200, 560), X(232, 470)),
                    (X(196, 500), X(166, 520)), (X(205, 400), X(262, 262)), (X(300, 400), X(330, 545)), (X(300, 520), X(272, 500)),
                    (X(262, 620), X(286, 740)), (X(300, 985), X(110, 990)), (X(50, 1000), X(0, 1100))))
    X = lambda x, y: (CX + x, y)
    blade(curve(X(0, 165), (X(28, 330), X(92, 470)), (X(58, 452), X(36, 440)), (X(30, 700), X(46, 1000)), (X(0, 1020), X(-46, 1000)),
                (X(-30, 700), X(-36, 440)), (X(-58, 452), X(-92, 470)), (X(-28, 330), X(0, 165))))
    tube(spline([(CX - 82, 1010, 34), (CX, 1022, 38), (CX + 82, 1010, 34)], 200)); 

def skull(cx, cy, k):
    poly = np.array([(45,130),(60,92),(170,72),(330,68),(440,92),(560,160),(622,242),(698,300),(718,365),(740,410),(800,455),(835,510),
      (850,560),(885,600),(935,715),(947,870),(908,1024),(870,1078),(862,1000),(850,925),(800,882),(720,888),(680,834),(560,808),(475,824),
      (430,752),(350,699),(290,694),(160,609),(122,530),(136,460),(180,436),(120,412),(80,350),(86,250),(46,190)], float) / 4
    a = np.array(Image.open(SRC).convert('RGB').crop((290, 1270, 540, 1560))).astype(np.float32)
    idx = ((a[:, :, None] - PAL[None, None]) ** 2).sum(-1).argmin(-1)
    m = np.zeros(idx.shape, np.uint8); cv2.fillPoly(m, [np.round(poly * 16).astype(np.int32)], 1, shift=4)
    w, h = int(250 * k * S), int(290 * k * S)
    big = np.stack([gaussian_filter(cv2.resize((idx == c).astype(np.float32), (w, h), interpolation=cv2.INTER_CUBIC), .55 * k * S) for c in range(4)], -1).argmax(-1)
    M = (gaussian_filter(cv2.resize(m.astype(np.float32), (w, h), interpolation=cv2.INTER_CUBIC), .6 * k * S) > .5).astype(np.uint8)
    pad = int(40 * S); big = np.pad(big, pad); M = np.pad(M, pad)
    x, y = int((cx - 125 * k) * S) - pad, int((cy - 145 * k) * S) - pad
    sl = (slice(y, y + big.shape[0]), slice(x, x + big.shape[1])); shadow(M, sl, 34, 9); img[sl][M > 0] = big[M > 0]

def flames():
    """fire of hell along the bottom, three rows deep; it dies out before the original begins"""
    rng = np.random.default_rng(6)   # the same fire at every scale
    n = N20 * 2 + N8; sl = (slice(0, H), slice(0, W))
    for row, (lo, hi, step, base) in enumerate(((330, 640, 104, 60), (200, 400, 92, 52), (90, 230, 84, 46))):
        lvl = np.zeros((H, W), np.uint8)
        dot = lambda p: [cv2.circle(lvl, (int(X * S * 16), int(Y * S * 16)), int(r * S * 16), 1, -1, shift=4) for X, Y, r in p]
        for x in np.arange(-40 + row * 30, 1800, step):
            x += rng.uniform(-24, 24); f = np.clip((1835 - x) / 900, 0, 1) ** .75
            h = rng.uniform(lo, hi) * (.8 + .4 * np.exp(-((x - 330) / 330) ** 2)) * f
            if h < 45: continue
            r = base * rng.uniform(.85, 1.25) * (.3 + .7 * f); a, b = rng.choice([-1, 1]) * rng.uniform(.5, 1) * 60 * f, rng.uniform(-1, 1) * 80 * f
            dot(spline([(x, PH + 30, r * 1.15), (x + a, PH - h * .38, r * .86), (x - a * .7, PH - h * .75, r * .40), (x + b * .4, PH - h, .4)], 500))
            if row < 2 and rng.random() < .4 and f > .5 and not 820 < x < 1180:   # a spark torn off
                X, Y = x + b * .4, PH - h
                dot(spline([(X + 8, Y - 28, .4), (X + 20 * np.sign(b), Y - 66, 13 * f), (X + 6, Y - 124, .4)], 120))
        lvl[:, int(1862 * S):] = 0
        t = np.pad(lvl, ((0, 1), (0, 0)), constant_values=1); lvl = binary_fill_holes(t)[:H].astype(np.uint8)
        shadow(lvl, sl, 24, 8)
        d = cv2.distanceTransform(np.pad(lvl, ((0, int(90 * S)), (0, 0)), mode='edge'), cv2.DIST_L2, 5)[:H] / S
        c = np.full(lvl.shape, GOLD, np.uint8)
        c[d > 6.5] = BLACK; c[d > 12] = RED; c[d + .8 * n > 24] = GOLD; c[d + 1.2 * n > 41] = WHITE; c[d + 1.2 * n > 50] = GOLD
        img[lvl > 0] = c[lvl > 0]

def sparkle(x, y, s, tilt=17):
    x0, y0, x1, y1 = box(np.array([[x - s * 1.1, y - s * 1.1], [x + s * 1.1, y + s * 1.1]]), 0)
    yy, xx = np.mgrid[y0:y1, x0:x1] / S; a = np.deg2rad(tilt)
    u, v = (xx - x) * np.cos(a) + (yy - y) * np.sin(a), -(xx - x) * np.sin(a) + (yy - y) * np.cos(a)
    ray = lambda p, q, l: np.abs(q) < 7.5 * np.clip(1 - np.abs(p) / l, 0, 1) ** .8
    m = ray(u, v, s) | ray(v, u, s * 1.02) | (np.hypot(u, v) < 19)
    img[y0:y1, x0:x1][m] = WHITE

# ---------------------------------------------------------------- the scene (left side)
wing(-1); wing(1)
# the serpent coils round the shaft: y, half width, radius all shrink towards the tail
ph = np.linspace(-.35 * np.pi, 7.5 * np.pi, 3200); g = (ph - ph[0]) / (ph[-1] - ph[0])
y = 1330 + 1490 * (1 - (1 - g) ** 1.28) ; amp = 262 * (1 - g) ** .62 + 62; rad = 84 * (1 - g) ** .62 + 15
body = np.stack([CX + amp * np.sin(ph), y - 30 * np.cos(ph) * (1 - g), rad], 1); front = np.cos(ph) < 0
cuts = np.r_[0, np.nonzero(np.diff(front.astype(int)))[0] + 1, len(ph)]
runs = [(a, b, front[a]) for a, b in zip(cuts[:-1], cuts[1:])]
for a, b, f in runs:
    if not f: tube(body[max(a - 45, 0):b + 45], trim=40)
trident_head()
tube(spline([(CX, 1020, 40), (CX, 2000, 36), (CX, 3000, 30), (CX, 3330, 26)], 1500))
for a, b, f in reversed(runs):
    if f: tube(body[max(a - 45, 0):b + 45], shade=34, trim=40 if b < len(ph) else 0)
# the devil's pointed tail
e = body[-1, :2]; t = np.array([-.55, .83]); n = np.array([-t[1], t[0]]); q = lambda a, b: e + t * a + n * b
blade(curve(q(-26, -15), (q(0, -22), q(-28, -66)), (q(60, -52), q(150, 0)), (q(60, 52), q(-28, 66)), (q(0, 22), q(-26, 15))))
# horns, then the head in front of everything
hx, hy = CX - 5, 1300
for pts in ([(hx - 150, hy - 235, 50), (hx - 330, hy - 330, 42), (hx - 420, hy - 520, 26), (hx - 372, hy - 700, .5)],
            [(hx + 60, hy - 215, 46), (hx + 190, hy - 330, 38), (hx + 215, hy - 500, 24), (hx + 150, hy - 640, .5)]):
    tube(spline(pts, 700), ribs=2.6, shade=34)
skull(hx, hy, 2.45)
flames()
for s in ((CX - 262, 1235, 210), (CX + 700, 1130, 140), (CX + 236, 905, 170), (CX - 305, 1712, 170), (CX + 262, 1968, 150), (CX - 200, 2500, 140), (CX - 610, 560, 130)): sparkle(*s)

# ---------------------------------------------------------------- assembly
col = cv2.resize(PAL[img], (PW, PH), interpolation=cv2.INTER_AREA) if S != 1 else PAL[img]
left = np.dstack([np.clip(col + .5, 0, 255).astype(np.uint8), np.full((PH, PW), 255, np.uint8)])
o = np.array(Image.open(SRC)); assert o.shape == (PH, 4000, 4)
out = np.hstack([left, o, left[:, ::-1]])
Image.fromarray(out).save(OUT)
back = np.array(Image.open(OUT)); print(out.shape, 'pixels of the original changed:', int((back[:, PW:PW + 4000] != o).any(-1).sum()))
