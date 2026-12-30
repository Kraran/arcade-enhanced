#!/usr/bin/env python3
"""Gives Scramble's flat 21:9 bezel some depth: the band around the game becomes
the walls of a black recess, with the screen at its bottom, and the ships, the
characters and the tentacles bulge and throw their shadow. The ship's nose, the
guns, the profile and the flute, which reach into the opening, pass in front of
the walls.

    relief_scramble.py flat_bezel.png scramble_bezel_21x9.png

Run it on Franck's flat drawing (7044 x 3019, or as here 4696 x 2013; too large
for the repository), never on its own result. The game has the place that
artwork/scramble/default.lay gives it: none of its texts is hidden. Needs numpy,
scipy and Pillow.

The light is worked out on a smaller picture, as a gain and an addition for each
point, then applied to the full drawing: its lines stay as sharp as before.
"""
import sys
import numpy as np
from PIL import Image, ImageDraw
from scipy import ndimage as nd

W, H = 3522, 1510                   # working size: all the lengths below are in its pixels
GLASS = (1385, 295, 2144, 1312)     # the bottom of the recess: left, top, right, bottom
RIM = (1315, 234, 2217, 1426)       # the drawing's opening, without what covers it

# One of the seven heads on the rocket, in its box; then the boxes.
SKULL = [(.0, .28), (.08, .1), (.35, .0), (.6, .02), (.85, .2), (.97, .42), (1., .6), (.95, .75), (.88, .95), (.78, 1.),
         (.6, .95), (.35, .72), (.2, .68), (.05, .6), (.12, .45)]
SKULLS = [(740, 113, 867, 268), (655, 168, 775, 330), (567, 236, 685, 392), (474, 320, 592, 476), (375, 372, 491, 529),
          (287, 434, 393, 580), (205, 503, 305, 623)]
# One of the three helmeted profiles, the first; the others are the same further down.
PROFILE = [(886, 450), (895, 428), (925, 412), (918, 400), (960, 394), (990, 397), (1000, 392), (1022, 394), (1070, 414),
           (1089, 435), (1085, 452), (1086, 470), (1102, 497), (1098, 512), (1117, 520), (1108, 552), (1095, 565),
           (1050, 562), (1000, 550), (960, 535), (905, 550), (880, 530), (885, 510), (905, 488), (895, 475)]
PROFILES = [(0, 0), (129, 157), (232, 356)]
# The tentacles: along their middle, how thick at each end.
TENTACLES = [
    ((10, 10), [(110, 1010), (145, 995), (155, 970), (145, 930), (120, 890), (80, 870), (40, 880), (15, 915)]),
    ((9, 9), [(190, 1040), (195, 990), (235, 955), (275, 960), (290, 985)]),
    ((4, 3), [(160, 930), (170, 900), (200, 883), (225, 900), (225, 930), (190, 955)]),
    ((10, 3), [(235, 1070), (275, 1025), (310, 1020), (328, 990), (325, 960), (335, 942), (350, 945), (370, 972)]),
    ((5, 2), [(330, 995), (355, 985), (375, 1010), (360, 1040), (342, 1055)]),
    ((9, 3), [(388, 1150), (400, 1105), (440, 1085), (468, 1105), (450, 1132)]),
    ((17, 17), [(140, 1270), (135, 1180), (150, 1110), (210, 1080), (270, 1085), (310, 1120), (318, 1165), (290, 1200), (200, 1220)]),
    ((14, 4), [(380, 1205), (430, 1190), (480, 1150), (530, 1135), (580, 1150), (603, 1190), (598, 1230), (610, 1275),
               (640, 1290), (700, 1285), (740, 1300), (767, 1340), (760, 1380), (730, 1390)]),
    ((12, 3), [(490, 1290), (520, 1250), (560, 1225), (640, 1215), (690, 1225), (725, 1250), (750, 1245), (755, 1228), (738, 1222)]),
    ((8, 3), [(630, 1400), (670, 1385), (705, 1410), (712, 1450), (725, 1475), (745, 1460)]),
    ((22, 22), [(0, 935), (60, 965), (105, 1010), (122, 1060), (112, 1110), (85, 1160), (55, 1210), (38, 1270), (38, 1350)]),
    ((22, 20), [(300, 1280), (340, 1240), (400, 1230), (450, 1270), (480, 1320), (530, 1350), (590, 1380), (630, 1430), (625, 1480), (605, 1510)]),
    ((16, 16), [(290, 1400), (350, 1385), (400, 1400), (435, 1440), (460, 1490), (480, 1510)]),
    ((34, 3), [(80, 1510), (90, 1400), (130, 1320), (220, 1255), (310, 1225), (350, 1190), (370, 1130), (372, 1075), (410, 1040),
               (450, 1030), (500, 1050), (540, 1065), (590, 1045), (620, 1040), (640, 1055), (635, 1068)]),
    ((17, 17), [(180, 1510), (210, 1460), (260, 1430), (310, 1422), (350, 1440), (380, 1480), (388, 1510)]),
]

# What stands out, outlined by hand: whether the opening or the picture's edge cuts
# it (that side must not look rounded), how far it bulges from its outline, how
# much, how high it is above the drawing (its shadow), the outline. From the back
# to the front.
THINGS = [
    # The second ship.
    (False, 16, .9, .5, [
        (1670, 65), (1715, 55), (1745, 50), (1738, 33), (1770, 33), (1760, 50), (1800, 62), (1850, 78), (1900, 72),
        (1970, 78), (2010, 90), (2029, 105), (2020, 112), (1950, 118), (1900, 128), (1850, 143), (1800, 130),
        (1730, 120), (1730, 110), (1745, 100), (1715, 80), (1670, 72)]),
    # The rocket of the seven heads.
    (True, 46, .7, .9, [
        (38, 540), (70, 500), (130, 460), (170, 405), (200, 400), (230, 405), (330, 340), (370, 320), (420, 285), (450, 285),
        (650, 190), (760, 150), (860, 268), (912, 220), (930, 250), (930, 280), (860, 320), (830, 350), (830, 385), (795, 430),
        (770, 445), (740, 470), (700, 490), (680, 520), (640, 560), (590, 565), (560, 590), (500, 610), (460, 640),
        (400, 655), (310, 665), (250, 680), (220, 660), (215, 640), (170, 640), (120, 600), (60, 570)]),
    *[(False, 34, 1., .55, [(x0 + u * (x1 - x0), y0 + v * (y1 - y0)) for u, v in SKULL]) for x0, y0, x1, y1 in SKULLS],
    # The big ship, the little one it carries.
    (False, 58, 1.15, 1.2, [
        (945, 95), (958, 70), (985, 45), (1030, 30), (1080, 25), (1130, 27), (1170, 37), (1205, 57), (1235, 78), (1250, 84),
        (1400, 90), (1415, 96), (1440, 90), (1475, 92), (1510, 108), (1530, 130), (1560, 135), (1600, 143), (1635, 165),
        (1665, 195), (1682, 222), (1684, 245), (1675, 265), (1655, 275), (1620, 285), (1560, 294), (1490, 292), (1420, 282),
        (1340, 268), (1290, 255), (1250, 262), (1215, 262), (1190, 250), (1170, 230), (1130, 225), (1110, 240), (1070, 272),
        (1010, 250), (985, 222), (1030, 202), (1075, 195), (1010, 165), (965, 130), (947, 105)]),
    (False, 34, 1.1, .8, [
        (912, 245), (915, 215), (935, 203), (965, 203), (1000, 222), (1062, 272), (1085, 272), (1100, 275), (1120, 287),
        (1150, 310), (1175, 340), (1188, 375), (1180, 397), (1150, 403), (1100, 398), (1060, 385), (1035, 355), (1030, 350),
        (1000, 325), (950, 290), (935, 285), (930, 262)]),
    # The three profiles and what flows behind them, the card with the rules.
    (True, 40, .7, .7, [
        (900, 478), (850, 540), (815, 600), (790, 660), (787, 720), (805, 775), (845, 840), (900, 900), (990, 968), (990, 1140),
        (1313, 1100), (1313, 940), (1240, 900), (1140, 860), (1080, 700), (1000, 550), (960, 500)]),
    *[(True, 28, 1., .5, [(x + dx, y + dy) for x, y in PROFILE]) for dx, dy in PROFILES],
    (False, 6, .5, .8, [(987, 857), (1228, 857), (1228, 1156), (987, 1156)]),
    # The rainbow at the bottom, then the horned one and its two guns.
    (True, 24, .9, .8, [
        (1290, 1283), (1340, 1305), (1400, 1350), (1450, 1410), (1480, 1460), (1495, 1510), (1440, 1510), (1420, 1460),
        (1380, 1400), (1330, 1345), (1290, 1310)]),
    (True, 42, 1., 1., [
        (780, 1510), (790, 1450), (815, 1400), (845, 1385), (870, 1370), (915, 1315), (950, 1280), (1000, 1240), (1050, 1215),
        (1105, 1223), (1110, 1210), (1050, 1195), (962, 1193), (1000, 1178), (1060, 1172), (1120, 1182), (1165, 1195),
        (1230, 1187), (1250, 1192), (1300, 1197), (1330, 1197), (1370, 1212), (1455, 1214), (1440, 1233), (1400, 1230),
        (1340, 1230), (1290, 1240), (1270, 1248), (1330, 1253), (1380, 1258), (1397, 1273), (1380, 1276), (1310, 1280),
        (1290, 1290), (1285, 1300), (1292, 1350), (1305, 1360), (1300, 1410), (1280, 1470), (1262, 1510)]),
    # The column, the green one, its gun and its hand.
    (True, 16, .8, .7, [(2537, 226), (2600, 226), (2600, 1125), (2537, 1125)]),
    (True, 44, .9, .8, [
        (2221, 430), (2250, 430), (2280, 430), (2290, 405), (2290, 360), (2270, 330), (2263, 312), (2275, 303), (2310, 305),
        (2320, 297), (2350, 298), (2350, 270), (2378, 255), (2400, 270), (2410, 300), (2440, 303), (2480, 305), (2490, 320),
        (2475, 340), (2460, 355), (2458, 380), (2465, 410), (2475, 425), (2520, 430), (2537, 428), (2537, 1100), (2221, 1100)]),
    (False, 14, 1., .8, [
        (2135, 608), (2150, 600), (2155, 590), (2168, 565), (2185, 555), (2265, 455), (2285, 440), (2290, 455), (2220, 555),
        (2208, 560), (2225, 580), (2205, 580), (2200, 605), (2250, 625), (2320, 650), (2335, 642), (2400, 675), (2395, 690),
        (2410, 720), (2450, 750), (2440, 760), (2390, 735), (2345, 705), (2300, 740), (2310, 770), (2340, 800), (2385, 825),
        (2390, 840), (2350, 830), (2310, 800), (2295, 760), (2280, 760), (2225, 838), (2205, 820), (2260, 750), (2240, 720),
        (2225, 695), (2190, 680), (2172, 668), (2178, 657), (2230, 670), (2245, 665), (2140, 618)]),
    (True, 22, 1., .6, [
        (2330, 710), (2345, 705), (2410, 740), (2470, 750), (2537, 735), (2537, 805), (2405, 812), (2350, 805), (2340, 790), (2345, 740)]),
    # The flute player, then her hand and the flute.
    (True, 60, 1.1, 1.2, [
        (2292, 1190), (2300, 1150), (2330, 1105), (2380, 1075), (2440, 1066), (2500, 1075), (2530, 1090), (2555, 1105),
        (2585, 1112), (2590, 1122), (2612, 1135), (2628, 1165), (2630, 1200), (2615, 1240), (2600, 1260), (2615, 1290),
        (2640, 1310), (2670, 1350), (2690, 1420), (2690, 1510), (2390, 1510), (2420, 1400), (2380, 1310), (2325, 1275),
        (2300, 1235)]),
    (False, 20, 1.1, .8, [
        (1995, 1500), (2010, 1460), (2075, 1400), (2078, 1385), (2100, 1395), (2120, 1375), (2125, 1355), (2140, 1355),
        (2138, 1325), (2150, 1330), (2170, 1345), (2250, 1295), (2280, 1290), (2282, 1300), (2210, 1350), (2242, 1410),
        (2270, 1460), (2300, 1510), (2230, 1510), (2210, 1460), (2140, 1440), (2100, 1435), (2050, 1470), (2050, 1510), (2000, 1510)]),
    # The soldiers: the two at the back, the second, the first, the one in front.
    (True, 30, .8, .7, [
        (3360, 490), (3370, 460), (3400, 447), (3450, 450), (3480, 480), (3500, 540), (3522, 560), (3522, 700), (3400, 620), (3365, 560)]),
    (False, 30, .8, .7, [
        (3175, 545), (3180, 520), (3205, 497), (3240, 495), (3270, 520), (3285, 560), (3310, 570), (3300, 650), (3260, 700),
        (3250, 800), (3190, 780), (3200, 720), (3140, 690), (3060, 690), (3060, 670), (3130, 650), (3170, 600)]),
    (False, 34, .9, .9, [
        (2995, 470), (3020, 455), (3050, 452), (3080, 475), (3097, 520), (3090, 550), (3105, 570), (3120, 610), (3110, 640),
        (3100, 680), (3150, 725), (3150, 735), (3100, 730), (3070, 745), (3040, 740), (2990, 710), (2950, 720), (2890, 670),
        (2895, 640), (2880, 575), (2920, 530), (2960, 530), (2995, 500)]),
    (True, 44, 1., 1.1, [
        (2603, 500), (2650, 485), (2690, 455), (2700, 445), (2735, 430), (2738, 405), (2760, 395), (2800, 387), (2840, 395),
        (2870, 425), (2880, 470), (2883, 490), (2870, 520), (2862, 540), (2870, 570), (2890, 600), (2892, 640), (2885, 670),
        (2950, 730), (2975, 755), (3040, 790), (3035, 795), (2970, 780), (2930, 795), (2880, 795), (2800, 800), (2760, 810),
        (2800, 850), (2870, 930), (2900, 960), (2900, 1000), (2885, 1030), (2860, 1130), (2915, 1190), (2915, 1215),
        (2870, 1220), (2800, 1205), (2800, 1150), (2790, 1030), (2800, 1000), (2790, 960), (2750, 870), (2700, 830), (2603, 850)]),
    (True, 40, 1., 1.1, [
        (3330, 1010), (3400, 1050), (3380, 1090), (3250, 1150), (3205, 1190), (3240, 1300), (3160, 1300), (3140, 1240),
        (3125, 1170), (3135, 1110), (3180, 1090), (3260, 1030)]),
    (True, 44, 1., 1.1, [
        (3235, 670), (3245, 630), (3290, 590), (3350, 585), (3385, 610), (3440, 630), (3500, 690), (3522, 730), (3522, 880),
        (3420, 880), (3395, 950), (3350, 970), (3300, 960), (3220, 930), (3160, 915), (3150, 880), (3060, 860), (3020, 835),
        (3020, 825), (3070, 805), (3140, 790), (3200, 790), (3240, 810), (3270, 830), (3290, 800), (3255, 770), (3245, 720)]),
]


def smooth(a, b, v):
    t = np.clip((v - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def soft(mask, radius):
    """Blurred mask; the wide blurs are done on a quarter of the size."""
    mask = mask.astype(np.float32)
    if radius < 6:
        return nd.gaussian_filter(mask, radius)
    h, w = mask.shape
    small = np.asarray(Image.fromarray(mask).resize((max(1, w // 4), max(1, h // 4)), Image.BOX))
    return np.asarray(Image.fromarray(nd.gaussian_filter(small, radius / 4)).resize((w, h), Image.BICUBIC))


def cast(mask, dx, dy, radius):
    """Shadow of a mask, thrown down and to the right."""
    out = np.zeros(mask.shape, np.float32)
    dx, dy = max(1, round(dx)), max(1, round(dy))
    out[dy:, dx:] = soft(mask, radius)[:-dy, :-dx]
    return np.clip(out, 0, 1)


def outline(points):
    im = Image.new('L', (W, H))
    ImageDraw.Draw(im).polygon([(float(x), float(y)) for x, y in points], fill=255)
    return np.asarray(im) > 0


def along(points, step=2.):
    """A smooth line through these points."""
    from scipy.interpolate import CubicSpline
    p = np.array(points, float)
    far = np.append(0, np.cumsum(np.hypot(*np.diff(p, axis=0).T)))
    return CubicSpline(far, p)(np.linspace(0, far[-1], int(far[-1] / step) + 2))


def tube(points, thick):
    """A tentacle: its disc rolled along."""
    im = Image.new('L', (W, H))
    d = ImageDraw.Draw(im)
    line = along(points)
    for (x, y), r in zip(line, np.linspace(*thick, len(line)) if thick[0] < 30 else np.interp(np.linspace(0, 1, len(line)), (0, .55, 1), (34, 20, 3))):
        d.ellipse((x - r, y - r, x + r, y + r), fill=255)
    return np.asarray(im) > 0


def main(bezel, result):
    src = Image.open(bezel).convert('RGBA')
    full = src.size
    assert abs(full[0] / full[1] - 7044 / 3019) < .002, 'the positions above only fit the supplied bezel'
    half = np.asarray(src.resize((W, H), Image.LANCZOS)).astype(np.float32)
    art, alpha = half[..., :3], half[..., 3] / 255
    hole = alpha < .5
    yy, xx = np.mgrid[0:H, 0:W].astype(np.float32)

    # What stands out: rounded, lit from above and a little from the left.
    gain = np.ones((H, W), np.float32)
    add = np.zeros((H, W), np.float32)
    raised = np.zeros((H, W), np.float32)
    things = [(True, max(t) * 1.1, .8, .45, tube(p, t)) for t, p in TENTACLES] + [(*t[:4], outline(t[4])) for t in THINGS]
    for cut, round_, bulge, height, mask in things:
        ys, xs = np.where(mask)
        s = np.s_[max(0, ys.min() - 90):ys.max() + 90, max(0, xs.min() - 90):xs.max() + 90]
        m = mask[s]
        k = soft(m, 1.2)
        shadow = 1 - np.clip(.70 * cast(m, 20 * height, 30 * height, 11 * height) + .32 * cast(m, 6 * height, 9 * height, 4 * height), 0, .8) * (1 - k)
        gain[s], add[s] = gain[s] * shadow, add[s] * shadow
        whole = np.pad(m | hole[s] if cut else m, 1, constant_values=cut)       # past the picture's edge too
        t = np.clip(nd.distance_transform_edt(whole)[1:-1, 1:-1] / round_, 0, 1)
        gy, gx = np.gradient(nd.gaussian_filter(round_ * np.sqrt(1 - (1 - t) ** 2), max(1.5, round_ / 10)))
        gx, gy = gx * bulge, gy * bulge
        lit = np.clip((.42 * gx + .62 * gy + .66) / np.sqrt(1 + gx ** 2 + gy ** 2), 0, 1)
        shine = (art[s].max(2) > 90) * lit ** 10 * 52
        gain[s] = gain[s] * (1 - k) + (.42 + .92 * lit) * k
        add[s] = add[s] * (1 - k) + shine * k
        raised[s] = np.maximum(raised[s], k)

    # The drawing darkens near the recess; what stands out stays in the light.
    away = np.hypot(np.maximum(np.maximum(RIM[0] - xx, xx - RIM[2]), 0), np.maximum(np.maximum(RIM[1] - yy, yy - RIM[3]), 0))
    dim = np.maximum(.5 + .5 * smooth(0, 80, away), raised)
    gain, add = gain * dim, add * dim

    # Walls: how near the rim each point is (1 at the rim, 0 at the screen), and which
    # wall it is on. The bottom one catches the light from above, the top one is dark.
    sides = np.stack([(GLASS[1] - yy) / (GLASS[1] - RIM[1]), (yy - GLASS[3]) / (RIM[3] - GLASS[3]),
                      (GLASS[0] - xx) / (GLASS[0] - RIM[0]), (xx - GLASS[2]) / (RIM[2] - GLASS[2])])
    near = np.clip(sides.max(0), 0, 1)
    wall = 3 + np.array([20, 78, 44, 44], np.float32)[sides.argmax(0)] * near ** 1.25
    # Shadow of the drawing's edge and of what reaches in, thrown further on the deep part.
    wall *= 1 - .72 * (cast(alpha, 6, 10, 5) * near + cast(alpha, 26, 38, 14) * (1 - near))
    wall *= smooth(0, .03, near)        # black where the screen begins

    def enlarge(a):
        return np.asarray(Image.fromarray(a.astype(np.float32)).resize(full, Image.BILINEAR))

    big = np.asarray(src)
    A = big[..., 3].astype(np.float32) / 255
    behind = np.ones(A.shape, np.float32)       # the walls, everywhere but on the glass
    left, top, right, bottom = (round(v * full[0] / W) for v in GLASS)
    behind[top:bottom, left:right] = 0
    behind *= 1 - A
    G, P, B = enlarge(gain), enlarge(add), enlarge(wall)
    cover = np.maximum(A + behind, 1e-3)
    planes = []
    for c, tint in enumerate((.94, .98, 1.06)):         # walls of a slightly cold black
        drawn = np.clip(big[..., c] * G + P, 0, 255)
        planes.append(Image.fromarray(np.clip((drawn * A + B * tint * behind) / cover + .5, 0, 255).astype(np.uint8)))
    planes.append(Image.fromarray(np.clip((A + behind) * 255 + .5, 0, 255).astype(np.uint8)))
    Image.merge('RGBA', planes).save(result, optimize=True)


if __name__ == '__main__':
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    main(*sys.argv[1:])
