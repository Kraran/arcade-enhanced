#!/usr/bin/env python3
"""Picture of Asteroids Deluxe's living bezel, and the places of its parts.

    python3 tools/living_astdelux.py [astdelux_bezel.png]

Writes artwork/astdelux_hd/cadre.png (the bezel's eight signs and its rocket, white on
nothing: their colour is the program's) and src/core/astdelux_bezel_pieces.h (where they
are). Needs numpy and OpenCV.
"""
import sys
from pathlib import Path

import cv2
import numpy as np

ROOT = Path(__file__).resolve().parent.parent
WIDTH = 480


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
    src = Path(sys.argv[1]) if len(sys.argv) > 1 else ROOT / "artwork/astdelux/astdelux_bezel.png"
    out = ROOT / "artwork/astdelux_hd"
    out.mkdir(exist_ok=True)
    red = cv2.imread(str(src), cv2.IMREAD_UNCHANGED)[..., 2]
    parts = [(x, y, 90, 86) for x in (128, 3782) for y in (1426, 1532, 1638, 1743)] + [(130, 1900, 86, 380)]
    places, high = pack([p[2:] for p in parts], WIDTH)
    signs = np.zeros((high, WIDTH, 4), np.uint8)
    signs[..., :3] = 255
    for i, (x, y, w, h) in enumerate(parts):
        u, v = places[i]
        signs[v:v + h, u:u + w, 3] = red[y:y + h, x:x + w]
    cv2.imwrite(str(out / "cadre.png"), signs, [cv2.IMWRITE_PNG_COMPRESSION, 9])

    lines = ["// Made by tools/living_astdelux.py: do not edit.", "#pragma once", "", '#include "astdelux_bezel.h"', "", "namespace ae::astdelux_pieces {", "",
             "// The signs, left then right from the top, then the left rocket: place in the bezel, place in cadre.png.", "inline constexpr AstdeluxBezel::Sign kSigns[] = {"]
    lines += [f"    {{{x}, {y}, {w}, {h}, {places[i][0]}, {places[i][1]}}}," for i, (x, y, w, h) in enumerate(parts)]
    lines += ["};", "", "} // namespace ae::astdelux_pieces", ""]
    (ROOT / "src/core/astdelux_bezel_pieces.h").write_text("\n".join(lines))


if __name__ == "__main__":
    main()
