#!/usr/bin/env python3
"""What Pac-Man's 21:9 bezel needs to come alive (src/core/pacman_bezel.h): its
characters, cherries, bubbles, stars and speed lines cut out, and the drawing
redone behind them.

    living_pacman.py pacman_bezel_wide.png out_folder pieces.h

Writes fond.png and pieces.png in out_folder (artwork/pacman_hd), both twice as
fine as the drawing, and the list of the pieces (src/core/pacman_bezel_pieces.h).
Needs numpy, scipy and Pillow.
"""
import os
import sys
import numpy as np
from PIL import Image, ImageDraw
from scipy import ndimage as nd
from scipy.interpolate import CubicSpline

if len(sys.argv) != 4:
    sys.exit(__doc__)
SRC, OUT, HEADER = sys.argv[1:4]
os.makedirs(OUT, exist_ok=True)
S = 2                               # how much finer the pictures are
flat = Image.new('RGBA', Image.open(SRC).size, (0, 0, 0, 255))
flat.alpha_composite(Image.open(SRC).convert('RGBA'))
flat = flat.convert('RGB')
W, H = flat.size
art = np.asarray(flat).astype(float)
big = np.asarray(flat.resize((W * S, H * S), Image.LANCZOS)).astype(float)
yy, xx = np.mgrid[0:H, 0:W].astype(float)
YY, XX = (np.mgrid[0:H * S, 0:W * S] + .5) / S - .5
value = art.max(2)


def finer(m, soft=.5):
    """A mask of the drawing on the finer grid, 0 to 1, its edge smooth."""
    f = nd.zoom(nd.gaussian_filter(m.astype(float), .6), S, order=1, mode='nearest', grid_mode=True)
    return np.clip((f - .5) / soft + .5, 0, 1)


def near(m, far):
    return nd.distance_transform_edt(~m) <= far


# --- The ring round the screen: how far its four edges are, all around ---
CX, CY, N = 1060., 443., 1440
angle = np.arange(N) * 2 * np.pi / N
reach = np.arange(200, 720, .25)
ray = np.stack([nd.map_coordinates(art[..., c], [CY + reach * np.sin(angle)[:, None], CX + reach * np.cos(angle)[:, None]], order=1) for c in range(3)], -1)
r, g, b = ray[..., 0], ray[..., 1], ray[..., 2]
kind = np.full(r.shape, 9)
kind[ray.max(-1) < 60] = 0
kind[(abs(r - 250) < 14) & (abs(g - 105) < 16) & (b < 40)] = 1                           # orange
kind[(r > 225) & (g > 220) & (b > 200)] = 2                                             # white
kind[((r > 235) & (g > 180) & (b < 40)) | ((r < 40) & (abs(g - 145) < 20) & (b > 230))] = 3  # yellow, blue
edges = np.full((N, 4), np.nan)
for i in range(N):
    k = kind[i]
    cut = [0, *(np.flatnonzero(np.diff(k)) + 1), len(k)]
    runs = [(k[a], reach[a], reach[e - 1]) for a, e in zip(cut, cut[1:]) if e - a >= 6 and k[a] != 9]
    for a in range(len(runs) - 2):
        x, y, z = runs[a:a + 3]
        if (x[0], y[0], z[0]) == (1, 2, 1) and 5.5 < y[2] - y[1] < 9.5 and y[1] - x[2] < 4 and z[1] - y[2] < 4:
            before, after = runs[a - 1][0] if a else 0, runs[a + 3][0] if a + 3 < len(runs) else 0
            if not (12 < x[2] - x[1] or 0):
                continue
            edges[i] = [x[1] if before == 0 and x[2] - x[1] < 21 else np.nan, (x[2] + y[1]) / 2, (y[2] + z[1]) / 2, z[2] if after in (2, 3) and z[2] - z[1] < 23 else np.nan]
            break
line = edges[:, 1].copy()
# What disagrees with its neighbours is not the ring.
known = np.flatnonzero(~np.isnan(line))
smooth_line = np.interp(np.arange(N), known, nd.median_filter(line[known], 15, mode='wrap'), period=N)
line[abs(line - smooth_line) > 3] = np.nan
# Read by eye where little of it is seen, between the cherries and the boots.
for at, far in {4: 616.4, 5: 615.5, 13: 595., 14: 591., 15: 587.3, 30: 514.4, 150: 514.7, 164: 589.3, 165: 594.2, 166: 598.3, 169: 610.2, 170: 613.9, 171: 616.8}.items():
    line[at * 4 - 2:at * 4 + 3] = far + (np.arange(-2, 3) * .25) * (0 if at in (4, 5) else -4.5 if at < 90 else 4.5 if at < 160 else 3.8)


def around(v, spread):
    """Known here and there: known everywhere."""
    k = np.flatnonzero(~np.isnan(v))
    # A knot each two degrees where it is known, joined softly.
    knots = [(np.mean(k[(k >= a) & (k < a + 8)]), np.mean(v[k[(k >= a) & (k < a + 8)]])) for a in range(0, N, 8) if ((k >= a) & (k < a + 8)).sum() >= 3]
    x, y = np.array(knots).T
    x, y = np.append(x, x[0] + N), np.append(y, y[0])
    return nd.gaussian_filter1d(CubicSpline(x, y, bc_type='periodic')(np.arange(N)), spread, mode='wrap')


# As an ellipse's, 1/r2 is what changes the least where it is hidden.
white0 = around(1 / line ** 2, 1.) ** -.5
gap = lambda j: np.clip(around(edges[:, j] - line, 6. if j != 3 else 24.), *np.nanpercentile(edges[:, j] - line, (5, 95)))
# Smooth, but for the two corners at the top.
soft = nd.gaussian_filter1d(white0, 14., mode='wrap')
corner = np.interp(np.arange(N) / 4, [236, 243, 294, 301], [0, 1, 1, 0])
white0 = soft + (white0 - soft) * corner
RING = np.stack([white0 + gap(0), white0, white0 + gap(2), white0 + gap(3)], 1)


def ring_at(x, y):
    """How far out of each of the ring's edges, in the drawing's pixels."""
    a = np.mod(np.arctan2(y - CY, x - CX), 2 * np.pi) / (2 * np.pi) * N
    rad = np.hypot(x - CX, y - CY)
    out = []
    for j in range(4):
        e = np.append(RING[:, j], RING[0, j])
        slope = np.gradient(RING[:, j]) * N / (2 * np.pi) / RING[:, j]
        lean = 1 / np.sqrt(1 + np.append(slope, slope[0]) ** 2)
        out.append((rad - np.interp(a, np.arange(N + 1), e)) * np.interp(a, np.arange(N + 1), lean))
    return out


inside = ring_at(xx, yy)[0] < 0

# --- The pieces: patches of colour between the black lines, named by a point in them ---
lab, n = nd.label(value >= 110)


def patches(points):
    ids = {lab[y, x] for x, y in points}
    assert 0 not in ids, [p for p in points if lab[p[1], p[0]] == 0]
    assert lab[5, 5] not in ids, [p for p in points if lab[p[1], p[0]] == lab[5, 5]]
    return np.isin(lab, list(ids))


def boxes(*of):
    """The patches wholly within these boxes."""
    ids = [i + 1 for i, s in enumerate(nd.find_objects(lab)) for q in of
           if s[1].start >= q[0] and s[0].start >= q[1] and s[1].stop <= q[2] and s[0].stop <= q[3] and i + 1 != lab[5, 5]]
    return np.isin(lab, ids)


def outlined(fill, holes=None, thick=10):
    """With its black lines and what they enclose, but these holes."""
    dark = value < 110
    room = nd.binary_propagation(fill, mask=fill | (dark & near(fill, 3) & inside) | (dark & near(fill, thick) & ~inside))
    m = nd.binary_fill_holes(room)
    if holes is not None:
        m &= ~near(holes, 1.)
    return m


outer = {}
hole = lambda *q: boxes(*q)
outer['HautGauche'] = outlined(boxes((360, 16, 549, 325), (510, 16, 580, 90)) & ~boxes((445, 260, 580, 330)))
outer['HautDroite'] = outlined(boxes((1470, 45, 1700, 290)), hole((1586, 196, 1634, 216)))
outer['BasGauche'] = outlined(boxes((298, 595, 666, 885), (570, 570, 666, 665)) & ~boxes((598, 668, 606, 674)) & ~boxes((590, 645, 616, 666)) & ~boxes((655, 580, 690, 606)) & ~boxes((610, 565, 665, 588), (635, 600, 681, 615)), hole((598, 668, 606, 674)))
outer['BasDroite'] = outlined(boxes((1465, 538, 1800, 902)) & ~boxes((1625, 540, 1705, 592), (1430, 640, 1500, 760)), hole((1578, 785, 1618, 816)))
CHERRIES = [((455, 250, 573, 344), (522, 275, 555, 302)), ((258, 295, 345, 383), (293, 307, 327, 346)), ((1810, 294, 1900, 374), (1846, 302, 1883, 336)),
            ((405, 520, 477, 615), (425, 537, 445, 577)), ((1634, 498, 1704, 592), (1664, 515, 1685, 555)), ((210, 700, 284, 795), (230, 717, 251, 758))]
for i, (q, h) in enumerate(CHERRIES):
    fill = boxes(q) & ~boxes(h)
    outer[f'Cerises{i}'] = outlined(fill, hole(h)) & near(fill, 3.5)
BUBBLES = [(642, 131), (589, 154), (1437, 123), (1754, 231), (1775, 292), (267, 456), (1894, 462), (244, 529), (1895, 632), (1805, 777)]
for i, p in enumerate(BUBBLES):
    y, x = np.nonzero(lab == lab[p[1], p[0] + 8])
    outer[f'Bulle{i}'] = np.hypot(xx - (x.min() + x.max()) / 2, yy - (y.min() + y.max()) / 2) <= (x.max() - x.min() + 1) / 2 + 2.2
outer['EtoileHaut'] = near(patches([(1058, 145)]), 3)
outer['EtoileBas'] = near(patches([(1058, 735)]), 3)

# --- Behind them all, redone: the ring, the frame, the panel, the yellow ---
taken = np.zeros((H, W), bool)
for m in outer.values():
    taken |= m
taken = near(taken, 3.)
known = ~taken


def spread_from(ok, soft):
    """The colours of `ok`, everywhere: the nearest there, or a soft mean of them."""
    if not soft:
        at = nd.distance_transform_edt(~ok, return_indices=True)[1]
        return art[at[0], at[1]]
    w = nd.gaussian_filter(ok.astype(float), soft) + 1e-9
    return np.stack([nd.gaussian_filter(art[..., c] * ok, soft) / w for c in range(3)], -1)


ORANGE, WHITE = np.array([251., 104., 2.]), np.array([254., 250., 244.])
yellow = known & (abs(art - (253, 195, 1)).max(2) < 14)
yellow_all = spread_from(yellow, 14)
PANEL = (444., 89.4, 1663., 798.7)
FRAME_OUT, FRAME_IN = (421.7, 63.7, 1686., 822.7), (431., 73., 1677., 813.3)
panel_ok = known & (xx > PANEL[0] + 2) & (xx < PANEL[2] - 2) & (yy > PANEL[1] + 2) & (yy < PANEL[3] - 2) & (ring_at(xx, yy)[3] > 2) & (value > 200) & (abs(art - ORANGE).max(2) > 60)
panel_ok &= ~near(value < 110, 3)
panel_all = spread_from(panel_ok, 0)
sky = nd.gaussian_filter((panel_all[..., 2] > panel_all[..., 0] + 120).astype(float), 1.5)
sky = np.clip((sky - .5) * 3 + .5, 0, 1)[..., None]
panel_all = np.array([253., 253., 253.]) * (1 - sky) + np.array([2., 144., 254.]) * sky
resize = lambda p: np.stack([nd.zoom(p[..., c], S, order=1, mode='nearest', grid_mode=True) for c in range(3)], -1)
over = lambda under, colour, much: under + (colour - under) * much[..., None]
cover = lambda d: np.clip(.5 - d * S, 0, 1)      # d: how far out, in the drawing's pixels


def box_out(q, round_):
    dx = np.maximum(q[0] + round_ - XX, XX - (q[2] - round_ - 0.))
    dy = np.maximum(q[1] + round_ - YY, YY - (q[3] - round_ - 0.))
    return np.hypot(np.maximum(dx, 0), np.maximum(dy, 0)) + np.minimum(np.maximum(dx, dy), 0) - round_


ring = ring_at(XX, YY)
redone = resize(yellow_all)
redone = over(redone, ORANGE, cover(box_out(FRAME_OUT, 14.)) * (1 - cover(box_out(FRAME_IN, 6.))))
redone = over(redone, resize(panel_all), cover(box_out(PANEL, 0.)))
redone = over(redone, ORANGE, cover(ring[3]))
redone = over(redone, WHITE, cover(ring[2]))
redone = over(redone, ORANGE, cover(ring[1]))
back = over(big, redone, finer(near(taken, 1.), 1.))
# The ring is the same all around: the drawing's own, uneven here and there, is not kept.
back = over(back, redone, np.clip(6 - ring[3], 0, 1) * np.clip(ring[0] + 6, 0, 1))
open_ = cover(ring[0])
fond = np.dstack([np.where(ring[0][..., None] < 3, ORANGE, back), 255 * (1 - open_)])
Image.fromarray(np.clip(fond + .5, 0, 255).astype('uint8')).save(os.path.join(OUT, 'fond.png'))

# --- The pieces' pictures ---
pictures = {}


def cell(name, m, colour=None, alpha=None, pad=3):
    y, x = np.nonzero(m)
    x0, y0, x1, y1 = max(0, x.min() - pad), max(0, y.min() - pad), min(W, x.max() + 1 + pad), min(H, y.max() + 1 + pad)
    s = np.s_[y0 * S:y1 * S, x0 * S:x1 * S]
    pictures[name] = ((x0, y0, x1 - x0, y1 - y0), np.dstack([(big if colour is None else colour)[s], 255 * alpha[s]]))


value2 = big.max(2)
dark_zone = finer(nd.binary_erosion(inside, iterations=2))
for name, m in outer.items():
    core = finer(nd.binary_erosion(m, iterations=1), 1.)
    if name.startswith('Etoile') or name.startswith('Bulle'):
        a = finer(m, 1.)
        cell(name, m, None, a)
        continue
    # Outside, what is left of the black line on the drawing's own colours.
    rim = np.clip(1.08 - value2 / 235, 0, 1) * finer(near(m, 1.5))
    a = np.maximum(core, np.where(dark_zone > .5, finer(m, 1.), rim))
    colour = big * core[..., None]          # the line is black
    colour = np.where(core[..., None] > .999, big, colour)
    if name == 'BasGauche':     # between the arm and the ball: none of the speed lines
        grayish = (big.max(2) - big.min(2) < .5 * value2) & (XX > 555) & (XX < 625) & (YY > 560) & (YY < 690) & (ring_at(XX, YY)[0] < 0)
        colour = np.where(grayish[..., None], 0., colour)
    cell(name, m, colour, a)

# Behind the ring: what it cuts goes on a little under it.
gray = (art.max(2) - art.min(2) < 34) & (value > 40)
lit = inside & (value > 60) & ~near(np.any([m for m in outer.values()], 0), 1.) & (ring_at(xx, yy)[0] < -1.5)
behind = {}
LACES = (500, 505, 535, 545)
in_box = lambda q: (xx >= q[0]) & (yy >= q[1]) & (xx < q[2]) & (yy < q[3])
behind['Boxeur'] = lit & in_box((420, 340, 705, 590)) & (~gray | in_box(LACES)) & ~in_box((600, 540, 705, 590))
behind['Fantome'] = lit & in_box((1475, 250, 1640, 375)) & (art[..., 2] > 150) & (art[..., 0] < 120) | (lit & in_box((1475, 250, 1640, 375)) & (art[..., 2] > art[..., 0] + 60))
behind['Coureur'] = lit & in_box((1455, 320, 1680, 580)) & ~gray & ~(art[..., 2] > art[..., 0] + 20)
covered = near(~inside | (ring_at(xx, yy)[0] > -3) | taken, 1.5)
for name, m in behind.items():
    m = nd.binary_opening(m, iterations=1) | (m & nd.binary_dilation(nd.binary_opening(m, iterations=1), iterations=2))
    if name == 'Fantome':       # its head, under a boot
        m |= (((xx - 1551) / 40) ** 2 + ((yy - 312) / 54) ** 2 < 1) & covered & (yy < 330)
    ok = m & ~covered
    if name == 'Coureur' or name == 'Boxeur':
        parts, many = nd.label(near(ok, 3.))
        ok &= parts == 1 + np.argmax(np.bincount(parts.ravel())[1:])
        m = ok.copy()
    plain = nd.binary_erosion(ok & (value > 175), iterations=2)     # no black line goes on
    at = nd.distance_transform_edt(~plain, return_indices=True)
    under_ring = ring_at(xx, yy)[0] > -3
    more = covered & (at[0] < np.where(under_ring, 26, 7)) & (nd.distance_transform_edt(~ok) < np.where(under_ring, 24, 5))
    grown = at[1]
    if name == 'Fantome':
        more = (covered & m) | (more & (xx > 1588) & (yy > 283))
    if name == 'Coureur':       # his nose stops there
        more &= (yy < 383) | (yy > 438)
    if name == 'Boxeur':        # his body is a ball
        more &= (np.hypot(xx - 504.5, yy - 431) < 71) | ((yy > 495) & (yy < 540))
    colour = art.copy()
    colour[more] = art[grown[0][more], grown[1][more]]
    whole = nd.binary_fill_holes(near(m, 2.6) & (inside | more) & ~(taken & ~more & ~m) | more | m)
    keep = resize(colour)
    keep = np.where(finer(near(more, 2.))[..., None] > .5, keep, big)
    lines = gray & ~in_box(LACES) & ~in_box((588, 398, 622, 430))   # none of the speed lines
    keep = keep * (1 - finer(near(lines & ~m, 1.) & ~m))[..., None]
    behind[name] = m
    cell(name, whole, keep, finer(whole, 1.))

# The speed lines, white on black: how white is how much of them there is.
taken_in = near(np.any(list(behind.values()), 0), 2.) | near(np.any(list(outer.values()), 0), 1.)
LINES = {'TraitsBoxeur': (575, 385, 665, 485), 'TraitsBasGauche': (538, 535, 705, 670), 'TraitsHautGauche': (575, 225, 660, 280), 'TraitsHaut': (1185, 136, 1262, 200),
         'TraitsBasDroite': (1345, 655, 1430, 745), 'TraitsFantome': (1430, 255, 1530, 373), 'TraitsCoureur': (1410, 385, 1540, 522)}
for name, q in LINES.items():
    m = in_box(q) & inside & (ring_at(xx, yy)[0] < -1.) & ~taken_in & (art.max(2) - art.min(2) < 60)
    a = finer(m, 1.) * np.clip(value2 / 250 - .06, 0, 1)
    cell(name, m & (value > 30), np.full(big.shape, 255.), a)

# --- Their eyes shut: the skin redone, a line drawn ---
EYES = {'HautGauche': [[(459, 88), (481, 87.5), (488, 100), (487, 137), (470, 142), (458, 128)], [(494, 87.5), (510, 87.5), (518, 108), (523, 124), (508, 128), (497, 117)]],
        'HautDroite': [[(1560, 80), (1602, 72), (1602, 88), (1585, 126), (1564, 124)]],
        'BasGauche': [[(473, 637), (497, 636), (527, 670), (529, 710), (512, 720), (486, 698)], [(524, 625), (540, 624), (568, 660), (573, 683), (556, 689), (540, 680)]],
        'BasDroite': [[(1568, 613.5), (1590, 613.5), (1590, 630), (1567, 680), (1544, 680), (1541, 648)], [(1588, 640), (1617, 620), (1640, 622), (1640, 660), (1620, 700), (1598, 703), (1588, 690)]],
        'Boxeur': [[(520, 383), (533, 383), (552, 410), (559, 430), (552, 442), (536, 443), (524, 420)]],
        'Coureur': [[(1546, 384), (1558, 382), (1602, 404), (1602, 414), (1588, 420), (1560, 408)], [(1572, 370), (1590, 370), (1616, 385), (1618, 398), (1600, 394), (1576, 382)], [(1550, 383), (1574, 370), (1614, 392), (1602, 412), (1580, 412)]]}
SHUT = {'HautGauche': [(458, 122, 486, 118, -11), (498, 112, 518, 112, -9)], 'HautDroite': [(1566, 110, 1596, 104, -11)],
        'BasGauche': [(490, 694, 526, 688, -15), (538, 672, 568, 668, -13)], 'BasDroite': [(1546, 664, 1577, 668, -13), (1594, 684, 1630, 678, -15)],
        'Boxeur': [(530, 424, 553, 432, -10)], 'Coureur': [(1552, 402, 1600, 412, -8), (1580, 384, 1612, 394, -6)]}
for name, eyes in EYES.items():
    (x0, y0, w, h), p = pictures[name]
    im = Image.new('L', (w * S, h * S))
    for e in eyes:
        ImageDraw.Draw(im).polygon([((x - x0) * S, (y - y0) * S) for x, y in e], fill=255)
    zone = np.asarray(im) > 0
    skin = (abs(p[..., :3] - (250, 197, 2)).max(2) < 16) & (p[..., 3] > 250)
    much = nd.gaussian_filter(skin.astype(float), 24) + 1e-9
    q = p.copy()
    for c in range(3):
        q[..., c][zone] = (nd.gaussian_filter(p[..., c] * skin, 24) / much)[zone]
    z = 4
    line_ = Image.new('L', (w * S * z, h * S * z))
    d = ImageDraw.Draw(line_)
    for ax, ay, bx, by, bow in SHUT[name]:
        pts = []
        for t in np.linspace(0, 1, 40):
            pts.append((((ax + (bx - ax) * t) - x0) * S * z, ((ay + (by - ay) * t + bow * 4 * t * (1 - t)) - y0) * S * z))
        for px, py in pts:
            rad = 2.1 * S * z
            d.ellipse((px - rad, py - rad, px + rad, py + rad), fill=255)
        d.line(pts, fill=255, width=int(4.2 * S * z))
    l = np.asarray(line_.resize((w * S, h * S), Image.BOX)) / 255.
    q[..., :3] *= 1 - l[..., None]
    pictures[name + 'Ferme'] = ((x0, y0, w, h), q)

# The ghost white, as the game's when the energizer runs out: its face is red.
(q, p) = pictures['Fantome']
blue = np.clip(p[..., 2:3] / 254., 0, 1)
face = (YY[q[1] * S:(q[1] + q[3]) * S, q[0] * S:(q[0] + q[2]) * S] < 328) & (nd.distance_transform_edt(p[..., 3] > 250) > 16)
dark_ = np.where(face[..., None], np.array([215., 0., 0.]), 0.)
pictures['FantomeBlanc'] = (q, np.dstack([dark_ + (np.array([248., 248., 255.]) - dark_) * blue, p[..., 3]]))

# --- All in one picture, and the list ---
WIDE = 2048
place, x, y, row = {}, 1, 1, 0
for name in sorted(pictures, key=lambda k: -pictures[k][1].shape[0]):
    h, w = pictures[name][1].shape[:2]
    if x + w + 1 > WIDE:
        x, y, row = 1, y + row + 2, 0
    place[name] = (x, y)
    x, row = x + w + 2, max(row, h)
sheet = np.zeros((y + row + 1, WIDE, 4))
for name, (x, y) in place.items():
    p = pictures[name][1].copy()
    # Under what is not there, the nearest colour: no fringe.
    at = nd.distance_transform_edt(p[..., 3] < 8, return_indices=True)[1]
    p[..., :3] = p[..., :3][at[0], at[1]]
    sheet[y:y + p.shape[0], x:x + p.shape[1]] = p
Image.fromarray(np.clip(sheet + .5, 0, 255).astype('uint8')).save(os.path.join(OUT, 'pieces.png'))
with open(HEADER, 'w', encoding='utf-8', newline='\n') as f:
    f.write('// Made by tools/living_pacman.py: the pieces of the bezel, where each is in\n// pieces.png, then on the drawing (x, y, width, height), and the white line\n// of its ring.\n#pragma once\n\nnamespace ae::pacman_pieces {\n\n')
    f.write('struct Piece {\n    float u, v, x, y, w, h;\n};\nenum Id {\n' + ''.join(f'    {k},\n' for k in pictures) + '    kCount\n};\n')
    f.write(f'constexpr float kSheetWide = {WIDE}.0f, kSheetHigh = {sheet.shape[0]}.0f, kFine = {S}.0f;\nconstexpr Piece kPieces[kCount] = {{\n')
    for k, ((bx, by, w, h), _) in pictures.items():
        f.write(f'    {{{place[k][0]}.0f, {place[k][1]}.0f, {bx}.0f, {by}.0f, {w}.0f, {h}.0f}}, // {k}\n')
    f.write('};\n\n// How far from (1060, 443), clockwise from the right.\nconstexpr int kRing = 240;\n')
    for k, j in ('Inner', 1), ('Outer', 2):
        f.write(f'constexpr float kRing{k}[kRing] = {{\n')
        side = RING[::N // 240, j]
        for i in range(0, 240, 12):
            f.write('    ' + ' '.join(f'{v:.1f}f,' for v in side[i:i + 12]) + '\n')
        f.write('};\n')
    f.write('\n} // namespace ae::pacman_pieces\n')
