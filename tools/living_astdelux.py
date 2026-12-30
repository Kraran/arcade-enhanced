#!/usr/bin/env python3
"""Pictures of Asteroids Deluxe's living bezel, and the list of their pieces.

    python3 tools/living_astdelux.py [astdelux_backdrop.png astdelux_bezel.png]

The cabinet's painted backdrop is cut into its rocks, its ships and its explosion,
from hand drawn outlines tightened on the paint; what a piece hides of another is
filled in from around it. Written in artwork/astdelux_hd:
    ciel.png       the sky without them
    peinture.png   the pieces (atlas)
    cadre.png      the bezel's eight signs and its rocket, white on nothing (atlas)
and src/core/astdelux_bezel_pieces.h: the pieces back to front, the brightest stars,
the bezel's lines. Needs numpy and OpenCV.
"""
import sys
from pathlib import Path

import cv2
import numpy as np

ROOT = Path(__file__).resolve().parent.parent
# Outlines, back to front: name, kind, depth (0 far .. 1 near), points. The points were
# taken on enlarged parts of the painting: corner of the part, then 2.4 pixels for one.
PARTS = dict(a=(180, 200), b=(560, 0), c=(980, 0), d=(700, 340), e=(1080, 340), f=(240, 560), g=(700, 640))
OUTLINES = [
    ("Rock", 0.10, "c", "395,490 620,480 720,510 800,600 900,700 920,780 910,870 800,890 650,1000 560,1000 440,980 395,960 390,750 280,740 300,680"),
    ("Rock", 0.15, "b", "950,700 975,675 1060,700 1040,880 970,830 945,760"),
    ("Rock", 0.20, "b", "95,410 200,340 350,290 450,280 530,310 640,560 725,660 710,720 600,780 410,860 290,835 190,770 130,690 40,630 30,570 60,460"),
    ("Rock", 0.30, "b", "1040,830 1110,800 1290,740 1380,770 1410,850 1410,980 1330,1020 1240,995 1090,1005 1030,930"),
    ("Rock", 0.35, "b", "940,290 1050,180 1170,155 1280,200 1325,250 1335,350 1400,460 1405,560 1300,670 1150,700 1060,705 930,620 860,555 930,480 950,395"),
    ("Rock", 0.45, "b", "1040,700 1270,670 1285,730 1260,800 1200,860 1150,855 1030,780"),
    ("Rock", 0.45, "b", "620,0 890,0 830,60 835,105 700,125 655,85"),
    ("Rock", 0.55, "b", "610,180 640,145 760,118 850,150 855,195 820,265 640,265"),
    ("Rock", 0.65, "b", "580,255 640,265 880,280 930,310 990,395 960,480 860,560 800,610 690,640 610,600 510,460 520,330"),
    ("Rock", 0.40, "b", "1185,0 1400,0 1390,60 1290,180 1180,110"),
    ("Rock", 0.60, "c", "400,0 1140,0 1120,260 1040,300 900,420 840,440 640,465 520,430 480,300 370,120"),
    ("Rock", 0.75, "c", "930,330 1000,290 1100,285 1125,350 1125,490 1090,580 1020,610 1020,650 985,690 950,650 910,560 850,470 850,420"),
    ("Edge", 0.00, "c", "1240,0 1425,0 1425,135 1300,165 1240,60"),
    ("Edge", 0.00, "c", "1425,370 1400,420 1380,650 1425,810"),
    ("Rock", 0.40, "d", "750,310 790,240 950,215 1010,260 1015,330 960,385 850,415 770,385"),
    ("Rock", 0.35, "d", "1030,290 1060,230 1160,195 1240,240 1262,320 1200,385 1080,392 1040,350"),
    ("Rock", 0.45, "e", "270,560 290,510 340,490 420,640 550,700 550,760 400,740 320,690 270,610"),
    ("Rock", 0.60, "e", "540,750 600,700 830,625 900,660 955,770 930,880 880,920 670,1035 610,1015 550,930"),
    ("Rock", 0.80, "e", "360,330 380,220 470,130 580,70 720,75 960,235 985,290 935,440 820,620 650,800 540,720 420,640 330,470 345,410"),
    ("Rock", 0.95, "e", "680,260 720,70 860,15 975,50 985,180 900,250 770,300 710,295"),
    ("Rock", 0.90, "e", "380,840 400,780 500,765 600,800 675,890 650,920 480,940 400,915"),
    ("Rock", 0.50, "e", "30,500 170,420 220,450 215,530 100,540 40,530"),
    ("Blast", 0.25, "b", "655,890 700,850 760,805 830,790 930,840 975,900 975,980 930,1050 840,1100 760,1090 690,1030 660,950"),
    ("Rock", 0.30, "b", "590,800 640,760 750,740 770,800 650,865 600,840"),
    ("Rock", 0.50, "d", "25,180 60,100 180,45 300,60 330,130 350,260 320,310 180,300 60,240"),
    ("Rock", 0.50, "d", "95,380 130,330 240,310 265,370 240,440 190,455 110,400"),
    ("Rock", 0.45, "d", "520,360 660,285 710,380 610,430 530,395"),
    ("Rock", 0.40, "d", "230,510 290,470 335,490 335,540 260,550"),
    ("Rock", 0.45, "d", "210,690 230,610 350,600 390,620 350,740 290,760 230,730"),
    ("Rock", 0.60, "d", "350,740 340,650 430,560 540,545 750,800 700,900 620,945 500,920 370,830"),
    ("Rock", 0.80, "d", "520,600 540,540 640,470 820,440 940,530 975,650 850,750 700,800 620,790 540,730"),
    ("Rock", 0.50, "a", "960,590 1010,550 1110,560 1140,600 1100,655 1030,675 985,640"),
    ("Rock", 0.55, "f", "885,290 960,215 1080,205 1155,250 1165,310 1110,375 1000,390 900,350"),
    ("Rock", 0.60, "f", "905,70 1000,40 1100,60 1115,110 1060,190 1000,205 920,150"),
    ("Rock", 0.75, "f", "710,170 780,100 900,120 955,190 940,260 860,300 800,265 740,260"),
    ("Rock", 0.55, "f", "1020,460 1100,390 1160,385 1220,450 1190,525 1080,530 1030,490"),
    ("Rock", 0.85, "f", "345,380 380,325 480,250 620,200 700,220 785,320 820,450 760,520 660,575 560,585 470,565 380,490"),
    ("Rock", 0.45, "f", "795,540 850,485 950,560 940,590 860,595 810,580"),
    ("Rock", 0.80, "g", "115,350 130,230 240,160 310,145 400,175 445,235 400,330 390,430 340,505 270,515 210,455 140,400"),
    ("Rock", 0.65, "f", "175,590 230,520 280,515 375,625 330,662 210,645"),
    ("Rock", 1.00, "f", "30,985 50,890 150,820 210,800 320,840 370,940 380,1017 40,1017"),
    ("Rock", 0.90, "f", "770,830 770,760 900,670 1000,670 1080,690 1150,800 1160,850 1110,930 970,935 870,900"),
    ("Rock", 1.00, "f", "685,900 750,855 850,870 865,940 830,975 750,980"),
    ("Rock", 0.80, "g", "315,660 340,610 450,580 520,620 525,690 490,725 370,710"),
    ("Rock", 0.35, "g", "805,95 840,45 905,60 905,125 860,125"),
    ("Raider", 0.55, "g", "595,310 625,290 620,262 700,268 760,310 750,325 800,375 825,365 855,395 830,405 855,455 840,470 700,385 610,375 615,365 640,365 620,325"),
    ("Raider", 0.65, "g", "760,200 800,195 800,105 900,125 905,120 980,145 1065,205 1000,195 1130,320 1170,295 1230,350 1190,350 1230,465 1200,472 1050,410 920,300 805,305 805,292 840,290 795,205"),
    ("Ship", 0.90, "a", "25,85 40,80 170,105 315,110 470,180 600,190 740,205 750,230 880,235 1060,265 1205,360 1165,465 1205,470 1200,485 1080,535 1050,520 950,425 900,440 945,500 950,560 1065,755 1130,740 1135,755 1050,820 810,970 785,960 800,900 665,710 590,720 510,705 450,640 450,580 480,530 310,355 215,340 110,305 55,245 60,200 20,180"),
]


def cut(paint):
    """The mask of each piece, whole: what others hide of it is in its outline."""
    h, w = paint.shape[:2]
    lit = cv2.GaussianBlur(paint.max(axis=2), (0, 0), 1.2)
    masks = []
    for kind, _, part, text in OUTLINES:
        ox, oy = PARTS[part]
        points = np.array([[ox + float(x) / 2.4, oy + float(y) / 2.4] for x, y in (p.split(",") for p in text.split())])
        for axis, end in ((0, w - 1), (1, h - 1)):  # those on an edge reach it
            points[points[:, axis] < 1.5, axis] = -8
            points[points[:, axis] > end - 1.5, axis] = end + 8
        poly = np.zeros((h, w), np.uint8)
        cv2.fillPoly(poly, [np.round(points).astype(np.int32)], 1)
        grow, core = (4, 5) if kind in ("Ship", "Raider") else (5, 7)
        disc = lambda r: cv2.getStructuringElement(cv2.MORPH_ELLIPSE, (2 * r + 1, 2 * r + 1))
        out, sure = cv2.dilate(poly, disc(grow)), cv2.erode(poly, disc(core))
        # On its edge, what is painted: the sky is black.
        m = (((lit > 34) & (out > 0)) | (sure > 0)).astype(np.uint8)
        m = cv2.morphologyEx(cv2.morphologyEx(m, cv2.MORPH_CLOSE, disc(2)), cv2.MORPH_OPEN, disc(1 if kind in ("Ship", "Raider") else 3))
        n, labels, stats, _ = cv2.connectedComponentsWithStats(m)
        masks.append((labels == 1 + int(np.argmax(stats[1:, cv2.CC_STAT_AREA]))).astype(np.uint8))
    return masks


def pack(sizes, width):
    """Rows of pictures, tallest first, 2 pixels apart."""
    places, x, y, row = {}, 0, 0, 0
    for i in sorted(range(len(sizes)), key=lambda i: -sizes[i][1]):
        w, h = sizes[i]
        if x + w > width:
            x, y, row = 0, y + row + 2, 0
        places[i] = (x, y)
        x, row = x + w + 2, max(row, h)
    return places, y + row


def main():
    given = sys.argv[1:]
    src = [Path(p) for p in given] if given else [ROOT / "artwork/astdelux" / n for n in ("astdelux_backdrop.png", "astdelux_bezel.png")]
    out = ROOT / "artwork/astdelux_hd"
    out.mkdir(exist_ok=True)
    paint = cv2.imread(str(src[0]), cv2.IMREAD_COLOR)
    h, w = paint.shape[:2]
    masks = cut(paint)
    disc = cv2.getStructuringElement(cv2.MORPH_ELLIPSE, (5, 5))

    # The sky: black where they were.
    all_of_them = cv2.dilate(np.maximum.reduce(masks), disc)
    soft = cv2.GaussianBlur((1 - all_of_them).astype(np.float32), (0, 0), 1.0) * (1 - all_of_them)
    sky = (paint * soft[..., None]).astype(np.uint8)

    # Its brightest stars, which twinkle: taken out of the sky, drawn by the program.
    grey = sky.max(axis=2)
    n, labels, stats, middles = cv2.connectedComponentsWithStats((grey > 70).astype(np.uint8))
    stars = []
    for i in range(1, n):
        x, y, sw, sh, area = stats[i]
        if not (3 <= area <= 60 and max(sw, sh) <= 10) or abs(middles[i][0] - 900) < 110 and abs(middles[i][1] - 395) < 110:
            continue
        spot = labels == i
        stars.append((float(sky[spot].max()) * area, middles[i], np.sqrt(area / np.pi), sky[spot].max(axis=0)))
        sky[cv2.dilate(spot.astype(np.uint8), disc) > 0] = 0
    stars = sorted(stars, key=lambda s: -s[0])[:260]
    cv2.imwrite(str(out / "ciel.png"), sky, [cv2.IMWRITE_PNG_COMPRESSION, 9])

    # The pieces, each with what those in front hide of it filled in, a little way.
    pictures, boxes = [], []
    front = np.zeros((h, w), np.uint8)
    kept = [None] * len(masks)
    for i in range(len(masks) - 1, -1, -1):
        m = masks[i]
        hidden = (cv2.dilate(front, disc) > 0) & (m > 0)
        x, y, bw, bh = cv2.boundingRect(m)
        x0, y0, x1, y1 = max(0, x - 2), max(0, y - 2), min(w, x + bw + 2), min(h, y + bh + 2)
        part, mask, gone = paint[y0:y1, x0:x1].copy(), m[y0:y1, x0:x1], hidden[y0:y1, x0:x1].astype(np.uint8)
        if gone.any():
            part = cv2.inpaint(part, np.maximum(gone, (mask == 0).astype(np.uint8)), 5, cv2.INPAINT_TELEA)
        alpha = cv2.GaussianBlur(mask.astype(np.float32), (0, 0), 0.8, borderType=cv2.BORDER_REPLICATE)
        alpha = np.clip((alpha - 0.25) / 0.6, 0, 1)
        kept[i] = np.dstack([part, (255 * alpha).astype(np.uint8)])
        boxes.insert(0, (x0, y0, x1 - x0, y1 - y0))
        front = np.maximum(front, m)
    pictures = kept
    places, high = pack([(p.shape[1], p.shape[0]) for p in pictures], 1536)
    atlas = np.zeros((high, 1536, 4), np.uint8)
    for i, p in enumerate(pictures):
        u, v = places[i]
        atlas[v:v + p.shape[0], u:u + p.shape[1]] = p
    cv2.imwrite(str(out / "peinture.png"), atlas, [cv2.IMWRITE_PNG_COMPRESSION, 9])

    # The bezel's signs (orange) and its rocket, white: the colour is the program's.
    bezel = cv2.imread(str(src[1]), cv2.IMREAD_UNCHANGED).astype(np.float32)
    red = bezel[..., 2]
    parts = []
    for bx in (128, 3782):
        for by in (1426, 1532, 1638, 1743):
            parts.append((bx, by, 90, 86))
    parts.append((130, 1900, 86, 380))
    places, high = pack([(p[2], p[3]) for p in parts], 480)
    signs = np.zeros((high, 480, 4), np.uint8)
    signs[..., :3] = 255
    for i, (x, y, pw, ph) in enumerate(parts):
        u, v = places[i]
        signs[v:v + ph, u:u + pw, 3] = red[y:y + ph, x:x + pw]
    cv2.imwrite(str(out / "cadre.png"), signs, [cv2.IMWRITE_PNG_COMPRESSION, 9])

    lines = ["// Made by tools/living_astdelux.py: do not edit.", "#pragma once", "", '#include "astdelux_bezel.h"', "", "namespace ae::astdelux_pieces {", "",
             "// Kind, depth, place in the painting, place in peinture.png.", "inline constexpr AstdeluxBezel::Piece kPieces[] = {"]
    pplaces, _ = pack([(p.shape[1], p.shape[0]) for p in pictures], 1536)
    for i, (kind, depth, _, _) in enumerate(OUTLINES):
        x, y, bw, bh = boxes[i]
        lines.append(f"    {{AstdeluxBezel::{kind}, {depth:.2f}f, {x}, {y}, {bw}, {bh}, {pplaces[i][0]}, {pplaces[i][1]}}},")
    lines += ["};", "", "// The stars that twinkle: place in the painting, half their size, colour.", "inline constexpr AstdeluxBezel::Star kStars[] = {"]
    for _, m, r, c in stars:
        lines.append(f"    {{{m[0]:.1f}f, {m[1]:.1f}f, {r:.1f}f, {{{c[2] / 255:.2f}f, {c[1] / 255:.2f}f, {c[0] / 255:.2f}f}}}},")
    lines += ["};", "", "// The signs, left then right from the top, then the left rocket: place in the bezel, place in cadre.png.", "inline constexpr AstdeluxBezel::Sign kSigns[] = {"]
    for i, (x, y, pw, ph) in enumerate(parts):
        lines.append(f"    {{{x}, {y}, {pw}, {ph}, {places[i][0]}, {places[i][1]}}},")
    lines += ["};", "", "} // namespace ae::astdelux_pieces", ""]
    (ROOT / "src/core/astdelux_bezel_pieces.h").write_text("\n".join(lines))
    print(len(pictures), "pieces,", len(stars), "stars, atlas", atlas.shape[1], "x", atlas.shape[0])


if __name__ == "__main__":
    main()
