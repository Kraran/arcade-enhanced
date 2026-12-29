"""What the living bezel (src/core/llander_panel.h) needs, from the pictures made by
moon.py nu, decal.py nu, shot.py and scene.py (README.md): the panel without what
moves, its lights, the balls' drawing, the Moon and the pieces, in
artwork/llander_hd, and where everything is, in src/core/llander_panel_places.h."""
import pathlib
import numpy as np
from PIL import Image, ImageDraw, ImageFilter
from layout import *
REPO = pathlib.Path(__file__).resolve().parents[2]
OUT = REPO / 'artwork/llander_hd'
OUT.mkdir(exist_ok=True)
GAP = 4
AW = sum(b[2] - b[0] for b in BARE) + GAP
AH = max(b[3] - b[1] for b in BARE)
AT = [0, BARE[0][2] - BARE[0][0] + GAP]


def beside(names, mode='RGB'):
    a = Image.new(mode, (AW, AH))
    for n, x in zip(names, AT):
        a.paste(Image.open(n + '.png').convert(mode), (x, 0))
    return a


def save(im, name):
    im.save(OUT / name, optimize=True)
    print(name, im.size, (OUT / name).stat().st_size // 1024, 'KB')


# The bare panel, fading into the bezel's own picture at its edges.
nu = beside(['nu0', 'nu1'], 'RGBA')
fade = Image.new('L', (AW, AH))
for b, x in zip(BARE, AT):
    w, h = b[2] - b[0], b[3] - b[1]
    e = np.minimum(np.minimum(np.arange(w), np.arange(w)[::-1])[None], np.minimum(np.arange(h), np.arange(h)[::-1])[:, None])
    fade.paste(Image.fromarray((np.clip(e / 10, 0, 1) * 255).astype(np.uint8)), (x, 0))
nu.putalpha(fade)
save(nu, 'tableau-nu.png')

# What lights up: nothing but it, to be added.
lit = np.asarray(beside(['lit0', 'lit1'])).astype(int)
lit = np.where(lit.max(2, keepdims=True) < 5, 0, lit).astype(np.uint8)
save(Image.fromarray(lit), 'tableau-allume.png')

# The low lights, each made as strong as the panel's own.
LW2, LH2 = W // 2, H // 2


def light(im, name):
    a = np.asarray(im.convert('RGB')).astype(float)
    # Nothing on the glass.
    m = Image.new('L', (W, H), 255)
    x, y, w, h = GAME
    ImageDraw.Draw(m).rounded_rectangle((x, y, x + w - 1, y + h - 1), 44, fill=0)
    a *= np.asarray(m.resize((LW2, LH2), Image.BOX)).astype(float)[..., None] / 255
    a[a.max(2) < 4] = 0
    save(Image.fromarray(np.clip(a, 0, 255).astype(np.uint8)), name)


side = Image.new('RGB', (LW2, LH2))
side.paste(Image.open('lumiere_right.png').convert('RGB'), (0, 0))
side.paste(Image.open('lumiere_left.png').convert('RGB'), (LW2 // 2, 0))
light(side, 'tableau-cote.png')
light(Image.open('lumiere_below.png'), 'tableau-bas.png')
light(Image.open('lumiere_above.png'), 'tableau-haut.png')

# The ball's drawing, half as much again: no seam when it turns.
ball = Image.open('ball.png').convert('RGB').resize((1024, 512), Image.LANCZOS)
wide = Image.new('RGB', (1536, 512))
wide.paste(ball, (0, 0))
wide.paste(ball.crop((0, 0, 512, 512)), (1024, 0))
save(wide, 'boule.png')

# The Moon goes round: its horizon made level, its right side melted into its left one.
m = np.asarray(Image.open('moon_nu.png').convert('RGB')).astype(float)
n = m.shape[0]
top = np.array([np.argmax(m[:, x].max(1) > 24) for x in range(n)], float)
top = np.convolve(np.pad(top, 40, 'edge'), np.ones(81) / 81, 'valid')
flat = np.zeros_like(m)
for x in range(n):
    flat[:, x] = np.roll(m[:, x], int(round(490 - top[x])), 0)
    k = int(round(490 - top[x]))
    if k < 0:
        flat[k:, x] = flat[k - 1, x]
OVER = 150
period = n - OVER
u = np.linspace(0, 1, OVER)[None, :, None]
u = u * u * (3 - 2 * u)
goes = flat[:, :period].copy()
goes[:, :OVER] = flat[:, period:] * (1 - u) + flat[:, :OVER] * u
# The Earth, over the horizon: seas, lands, clouds, lit from the same side.
rng = np.random.default_rng(5)
R = 23
S = 8
yy, xx = np.mgrid[-R * S - S:R * S + S, -R * S - S:R * S + S] / (R * S)
r2 = xx ** 2 + yy ** 2


def noise(p, seed):
    g = np.random.default_rng(seed)
    q = r2.shape[0]
    f = np.fft.fftfreq(q)[:, None] ** 2 + np.fft.fftfreq(q)[None] ** 2
    v = np.fft.ifft2(np.fft.fft2(g.normal(size=(q, q))) * np.where(f > 0, 1 / np.maximum(f, 1e-9) ** p, 0)).real
    return (v - v.mean()) / v.std()


land, cloud = noise(1.1, 3), noise(.95, 8)
c = np.where((land > .7)[..., None], np.array([120., 105, 70]), np.array([28., 72, 165]))
k = np.clip((cloud - .1) * 1.1, 0, .95)[..., None]
c = c * (1 - k) + 245 * k
z = np.sqrt(np.clip(1 - r2, 0, 1))
lum = np.clip((-.62 * xx - .45 * yy + .64 * z) * 1.35, 0, 1)[..., None]
earth = Image.fromarray(np.clip(np.where((r2 < 1)[..., None], c * lum, 0), 0, 255).astype(np.uint8)).resize((2 * R + 2,) * 2, Image.LANCZOS)
e = np.asarray(earth).astype(float)
ex, ey = 700, 390
goes[ey:ey + e.shape[0], ex:ex + e.shape[1]] = np.maximum(goes[ey:ey + e.shape[0], ex:ex + e.shape[1]], e)
save(Image.fromarray(np.clip(goes * .86, 0, 255).astype(np.uint8)), 'lune.png')

# The pieces, and the wires in front of the balls under them.
pc = Image.open('pieces.png').convert('RGBA')
for i in range(2):
    pc.paste(Image.open(f'fils{i}.png').convert('RGBA').crop((0, 0, 320, 320)), [(440, 180), (60, 640)][i])
# No black in what is transparent: it would show at the edges.
a = np.asarray(pc).astype(float)
soft, al = a[..., :3] * a[..., 3:] / 255, a[..., 3].copy()
rgb = a[..., :3].copy()
for _ in range(3):
    s = Image.merge('RGB', [Image.fromarray(np.clip(soft[..., k], 0, 255).astype(np.uint8)) for k in range(3)]).filter(ImageFilter.BoxBlur(2))
    q = np.asarray(Image.fromarray(al.astype(np.uint8)).filter(ImageFilter.BoxBlur(2))).astype(float)
    fill = np.asarray(s).astype(float) * 255 / np.maximum(q, 1)[..., None]
    rgb = np.where((al == 0)[..., None] & (q > 0)[..., None], np.clip(fill, 0, 255), rgb)
    soft, al = np.where((al == 0)[..., None], rgb, soft), np.where((al == 0) & (q > 0), 255, al)
a[..., :3] = rgb
save(Image.fromarray(a.astype(np.uint8)), 'pieces.png')

# Where everything is.
f = lambda *v: '{' + ', '.join(f'{q:.1f}f' for q in v) + '}'
L = ['// Made by tools/lem_bezel/living.py from layout.py: where the instruments are, in the',
     "// bezel's units, and their pictures in artwork/llander_hd.", '#pragma once', '', 'namespace ae::llander_places {', '',
     'struct Spot { float x, y, w, h; };', 'struct Bar { float x, top, foot, side; }; // a white column, 14 wide; the needle on its outer side',
     'struct Dial { float x, y, r; };', '', '// The bare panel: a part of the bezel, and where it starts in tableau-nu.png and tableau-allume.png.',
     'struct Part { float x, y, w, h, u, v; };']
L.append('inline constexpr Part kParts[] = {' + ', '.join(f(b[0], b[1], b[2] - b[0], b[3] - b[1], x, 0) for b, x in zip(BARE, AT)) + '};')
bars = []
for x, y, w, h, ti, *_, v in M:
    if ti.startswith('ALT /'):
        tape = (x, y + 46, w, h - 70)
    elif v[1] is None:
        weight = (x + w / 2, y + 46, y + h - 24, 1)
    else:
        bars += [(x + w / 2 + s * 36, y + 46, y + h - 24, s) for s in (-1, 1)]
L.append('inline constexpr Bar kBars[] = {' + ',\n    '.join(f(*b) for b in bars) + '};')
L.append('inline constexpr Bar kWeight = ' + f(*weight) + '; // its white column, 26 wide, starts 2 to the left')
L.append('inline constexpr Spot kTapes = ' + f(*tape) + '; // the two tapes, 84 wide: around x + 62 and x + w - 58')
L.append('inline constexpr Dial kBalls[] = {' + ', '.join(f(a, b, r * .66) for a, b, r in FDAI) + '};')
L.append('inline constexpr Dial kPointer = ' + f(*XPTR[0]) + ';')
L.append('inline constexpr Spot kTimers[] = {' + ', '.join(f(*q[:4]) for q in TIMERS) + '};')
L.append('inline constexpr Dial kContact = ' + f(CONTACT[0], CONTACT[1] + 4, 34) + ';')
x, y, w, h = ABORT
L.append('inline constexpr Spot kAbort[] = {' + f(x + 92 - 50, y + h / 2 - 50, 100, 100) + ', ' + f(x + 182, y + 26, h + 8, h - 52) + '};')
L.append('inline constexpr Spot kTiles[] = {' + ',\n    '.join(f(a - c / 2, b - d / 2, c, d) for a, b, c, d, _ in cw()) + '};')
L.append('inline constexpr Spot kLegends[] = {' + ',\n    '.join(f(a, b, c, d) for a, b, c, d, _ in legends()) + '};')
L.append('inline constexpr Spot kDisplay = ' + f(*EL) + ';')
pts = rpoly(grow(-9), 40)
L.append('inline constexpr float kWindow[][2] = {' + ',\n    '.join(f(*q) for q in pts) + '};')
L.append('inline constexpr float kWindowMiddle[2] = {718.0f, 313.0f};')
L += ['', '} // namespace ae::llander_places', '']
(REPO / 'src/core/llander_panel_places.h').write_text('\n'.join(L))
