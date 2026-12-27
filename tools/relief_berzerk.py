#!/usr/bin/env python3
"""Gives Berzerk's flat 21:9 bezel some depth: the black band around the game
becomes the walls of a recess, with the screen at its bottom, and the characters
bulge and throw their shadow. The robot's and the hero's arms, which reach into
the opening, pass in front of the walls.

    relief_berzerk.py flat_bezel.png berzerk_bezel_21x9.png

Run it on the flat drawing (berzerk_bezel_21x9.png before this tool was added, in
the repository's history), never on its own result. The game keeps the place that
artwork/berzerkf/default.lay gives it. Needs numpy, scipy and Pillow.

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
GLASS = (1366, 382, 2650, 1351)     # the bottom of the recess, 12 around the game: left, top, right, bottom
RIM = (1268, 288, 2740, 1447)       # the drawing's opening, without the arms and the face that cover it
RULES = (1345, 1465, 1945, 1715)    # the card with the game's rules, kept clear of the shadow
ROUND = 42.0                        # how far from their outline the characters bulge

# The characters, outlined by hand on parts of the drawing: the part's corner,
# whether the opening cuts the character (that side must not look rounded), how
# much it bulges, the outline. In order from the back to the front.
CHARACTERS = [
    # The robot behind, top left.
    ((800, 0), False, 1.0, [
        (302, 14), (322, 38), (350, 40), (352, 62), (372, 84), (404, 68), (410, 78), (402, 98), (438, 118),
        (462, 145), (458, 172), (400, 212), (240, 216), (212, 200), (178, 226), (150, 226), (132, 200),
        (138, 172), (165, 150), (164, 118), (196, 100), (202, 68), (216, 72), (228, 92), (256, 66), (258, 38),
        (284, 40)]),
    # The robot being shot.
    ((800, 0), False, 1.0, [
        (372, 198), (396, 215), (424, 226), (420, 248), (446, 274), (468, 252), (476, 260), (470, 286),
        (500, 304), (520, 326), (552, 366), (570, 408), (562, 446), (506, 490), (484, 488), (450, 440),
        (446, 478), (424, 536), (336, 532), (332, 514), (388, 496), (336, 486), (320, 462), (356, 450),
        (296, 434), (288, 420), (304, 394), (272, 342), (226, 300), (232, 260), (262, 268), (272, 242),
        (300, 262), (330, 248), (328, 220), (350, 214)]),
    # Its torn-off hand.
    ((800, 0), False, 1.0, [
        (66, 366), (92, 344), (118, 348), (122, 320), (134, 322), (150, 356), (208, 356), (206, 392),
        (226, 414), (180, 470), (150, 484), (100, 548), (48, 552), (4, 500), (2, 466), (30, 400)]),
    # The big robot and its fist.
    ((2350, 0), True, 1.15, [
        (374, 20), (392, 26), (424, 60), (444, 44), (444, 66), (430, 74), (464, 118), (494, 124), (498, 140),
        (522, 98), (532, 104), (524, 142), (554, 172), (572, 178), (640, 262), (666, 258), (736, 296),
        (830, 330), (900, 350), (1000, 362), (1082, 420), (1114, 494), (1150, 536), (1176, 600), (1170, 650),
        (1132, 716), (1104, 744), (1070, 754), (900, 660), (896, 720), (872, 758), (842, 764), (790, 738),
        (742, 650), (744, 560), (690, 490), (640, 476), (576, 498), (540, 410), (506, 360), (498, 430),
        (470, 492), (430, 514), (388, 520), (388, 340), (300, 284), (80, 286), (102, 246), (160, 184),
        (172, 160), (212, 138), (228, 86), (242, 84), (256, 128), (290, 104), (320, 74), (312, 46), (336, 60),
        (358, 26)]),
    # The hero.
    ((600, 980), False, 1.15, [
        (656, 52), (672, 48), (694, 62), (692, 88), (714, 96), (708, 152), (724, 178), (764, 230), (760, 272),
        (738, 320), (712, 358), (664, 410), (600, 450), (560, 478), (566, 500), (640, 532), (684, 570),
        (688, 620), (694, 680), (690, 740), (656, 740), (650, 670), (632, 636), (640, 600), (560, 580),
        (520, 566), (440, 556), (360, 594), (300, 608), (220, 620), (130, 650), (92, 690), (80, 730), (50, 732),
        (38, 690), (72, 642), (150, 580), (200, 558), (290, 556), (400, 480), (424, 450), (450, 414), (430, 402),
        (428, 374), (500, 318), (500, 304), (410, 296), (330, 340), (324, 380), (300, 392), (264, 370),
        (264, 346), (310, 308), (396, 236), (440, 230), (530, 238), (586, 262), (606, 250), (602, 200),
        (606, 168), (640, 160), (690, 180), (696, 210), (670, 270), (710, 272), (712, 200), (690, 160),
        (668, 130), (656, 96)]),
    # The face, bottom right.
    ((2520, 1000), True, 1.15, [
        (203, 120), (270, 116), (360, 112), (440, 96), (446, 56), (456, 84), (430, 122), (466, 142), (530, 140),
        (540, 90), (552, 150), (540, 184), (584, 244), (582, 300), (614, 356), (600, 416), (580, 420),
        (560, 480), (500, 540), (470, 540), (420, 584), (300, 620), (200, 660), (80, 696), (48, 676)]),
]

src = Image.open(BEZEL).convert('RGBA')
assert src.size == FULL, 'the positions above only fit the supplied bezel'
half = np.asarray(src.resize((W, H), Image.LANCZOS)).astype(np.float32)
art, alpha = half[..., :3], half[..., 3] / 255
hole = alpha < .5
yy, xx = np.mgrid[0:H, 0:W].astype(np.float32)


def smooth(a, b, v):
    t = np.clip((v - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def soft(mask, radius):
    """Blurred mask; the wide blurs are done on a quarter of the size."""
    mask = mask.astype(np.float32)
    if radius < 6:
        return nd.gaussian_filter(mask, radius)
    small = np.asarray(Image.fromarray(mask).resize((W // 4, H // 4), Image.BOX))
    return np.asarray(Image.fromarray(nd.gaussian_filter(small, radius / 4)).resize((W, H), Image.BICUBIC))


def cast(mask, dx, dy, radius):
    """Shadow of a mask, thrown down and to the right."""
    out = np.zeros((H, W), np.float32)
    out[dy:, dx:] = soft(mask, radius)[:-dy, :-dx]
    return np.clip(out, 0, 1)


def outline(corner, points):
    im = Image.new('L', (W, H))
    ImageDraw.Draw(im).polygon([(x + corner[0], y + corner[1]) for x, y in points], fill=255)
    return np.asarray(im) > 0


# Characters: rounded bodies, lit from above and a little from the left.
gain = np.ones((H, W), np.float32)
add = np.zeros((H, W), np.float32)
raised = np.zeros((H, W), np.float32)
for corner, cut, bulge, points in CHARACTERS:
    mask = outline(corner, points)
    k = soft(mask, 1.2)
    shadow = 1 - np.clip(.74 * cast(mask, 20, 30, 11) + .30 * cast(mask, 6, 9, 4), 0, .82) * (1 - k)
    gain, add = gain * shadow, add * shadow
    ys, xs = np.where(mask)
    s = np.s_[max(0, ys.min() - 60):ys.max() + 60, max(0, xs.min() - 60):xs.max() + 60]
    t = np.clip(nd.distance_transform_edt((mask | hole)[s] if cut else mask[s]) / ROUND, 0, 1)
    gy, gx = np.gradient(nd.gaussian_filter(ROUND * np.sqrt(1 - (1 - t) ** 2), 4))
    gx, gy = gx * bulge, gy * bulge
    lit = np.clip((.42 * gx + .62 * gy + .66) / np.sqrt(1 + gx ** 2 + gy ** 2), 0, 1)
    shine = (art[s].max(2) > 90) * lit ** 10 * 58
    gain[s] = gain[s] * (1 - k[s]) + (.42 + .92 * lit) * k[s]
    add[s] = add[s] * (1 - k[s]) + shine * k[s]
    raised = np.maximum(raised, k)

# The drawing darkens near the recess; what stands out stays in the light.
away = np.hypot(np.maximum(np.maximum(RIM[0] - xx, xx - RIM[2]), 0), np.maximum(np.maximum(RIM[1] - yy, yy - RIM[3]), 0))
dim = np.maximum(.5 + .5 * smooth(0, 80, away), raised)
dim[RULES[1]:RULES[3], RULES[0]:RULES[2]] = 1
gain, add = gain * dim, add * dim

# Walls: how near the rim each point is (1 at the rim, 0 at the screen), and which
# wall it is on. The bottom one catches the light from above, the top one is dark.
sides = np.stack([(GLASS[1] - yy) / (GLASS[1] - RIM[1]), (yy - GLASS[3]) / (RIM[3] - GLASS[3]),
                  (GLASS[0] - xx) / (GLASS[0] - RIM[0]), (xx - GLASS[2]) / (RIM[2] - GLASS[2])])
near = np.clip(sides.max(0), 0, 1)
wall = 3 + np.array([20, 78, 44, 44], np.float32)[sides.argmax(0)] * near ** 1.25
# Shadow of the drawing's edge and of the arms, thrown further on the deep part.
wall *= 1 - .72 * (cast(alpha, 6, 10, 5) * near + cast(alpha, 26, 38, 14) * (1 - near))
wall *= smooth(0, .03, near)        # black where the screen begins


def enlarge(a):
    return np.asarray(Image.fromarray(a.astype(np.float32)).resize(FULL, Image.BILINEAR))


big = np.asarray(src)
A = big[..., 3].astype(np.float32) / 255
behind = np.ones((FULL[1], FULL[0]), np.float32)    # the walls, everywhere but on the glass
behind[2 * GLASS[1]:2 * GLASS[3], 2 * GLASS[0]:2 * GLASS[2]] = 0
behind *= 1 - A
G, P, B = enlarge(gain), enlarge(add), enlarge(wall)
cover = np.maximum(A + behind, 1e-3)
planes = []
for c, tint in enumerate((.94, .98, 1.06)):         # walls of a slightly cold black
    drawn = np.clip(big[..., c] * G + P, 0, 255)
    planes.append(Image.fromarray(np.clip((drawn * A + B * tint * behind) / cover + .5, 0, 255).astype(np.uint8)))
planes.append(Image.fromarray(np.clip((A + behind) * 255 + .5, 0, 255).astype(np.uint8)))
Image.merge('RGBA', planes).save(OUT, optimize=True)
