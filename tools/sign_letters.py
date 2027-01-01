#!/usr/bin/env python3
"""The letters painted on Frogger's wooden sign (src/core/frogger_sign.h).

Takes the outlines of the letters its messages use from Russo One
(assets/fonts, SIL OFL 1.1), and writes them as polygons in
src/core/sign_letters.cpp. Needs fontTools.

    python3 tools/sign_letters.py
"""
import re
from pathlib import Path

from fontTools.pens.basePen import BasePen
from fontTools.ttLib import TTFont

ROOT = Path(__file__).resolve().parent.parent
STEPS = 4  # lines for a curve


class Lines(BasePen):
    def __init__(self, glyphs):
        super().__init__(glyphs)
        self.rings = []

    def _moveTo(self, p):
        self.rings.append([p])

    def _lineTo(self, p):
        self.rings[-1].append(p)

    def _curveToOne(self, b, c, d):
        a = self._getCurrentPoint()
        for k in range(1, STEPS + 1):
            t, u = k / STEPS, 1 - k / STEPS
            self.rings[-1].append(tuple(u**3 * a[i] + 3 * u * u * t * b[i] + 3 * u * t * t * c[i] + t**3 * d[i] for i in (0, 1)))

    def _qCurveToOne(self, b, c):
        a = self._getCurrentPoint()
        for k in range(1, STEPS + 1):
            t, u = k / STEPS, 1 - k / STEPS
            self.rings[-1].append(tuple(u * u * a[i] + 2 * u * t * b[i] + t * t * c[i] for i in (0, 1)))


def main():
    # Every letter of its messages: the strings with a '|' of frogger_sign.cpp.
    source = (ROOT / "src/core/frogger_sign.cpp").read_text(encoding="utf-8")
    texts = [t for t in re.findall(r'"([^"]*)"', source) if "|" in t]
    letters = sorted(set("".join(texts)) - set("|# ") | set("0123456789"))
    font = TTFont(ROOT / "assets/fonts/RussoOne-Regular.ttf")
    glyphs, names = font.getGlyphSet(), font.getBestCmap()
    points, rings, table = [], [], []
    for c in letters:
        pen = Lines(glyphs)
        glyphs[names[ord(c)]].draw(pen)
        first = len(rings)
        for ring in pen.rings:
            dots = [(round(x), round(y)) for x, y in ring]
            dots = [p for k, p in enumerate(dots) if p != dots[k - 1]]
            rings.append(len(dots))
            points += dots
        table.append((ord(c), glyphs[names[ord(c)]].width, first, len(rings) - first))

    def rows(items, per):
        return "".join("    " + ", ".join(items[k:k + per]) + ",\n" for k in range(0, len(items), per))

    out = '// Made by tools/sign_letters.py: outlines of Russo One, by Jovanny Lemonad\n// (SIL OFL 1.1, assets/fonts/LICENCES-POLICES.txt).\n#include "core/sign_letters.h"\n\nnamespace ae {\n\nnamespace {\n\n'
    out += "constexpr int16_t kPoints[][2] = {\n" + rows([f"{{{x}, {y}}}" for x, y in points], 14) + "};\n"
    out += "constexpr uint8_t kRings[] = { // how many points each has\n" + rows([str(n) for n in rings], 30) + "};\n"
    out += "struct Entry {\n    char32_t letter;\n    int16_t width;\n    uint8_t first, rings;\n};\n"
    out += "constexpr Entry kLetters[] = {\n" + rows([f"{{0x{c:04X}, {w}, {f}, {n}}}" for c, w, f, n in table], 6) + "};\n\n} // namespace\n\n"
    out += """SignLetter sign_letter(char32_t c) {
    SignLetter out;
    const Entry* found = nullptr;
    for (const Entry& e : kLetters)
        if (e.letter == c) found = &e;
    if (!found) return out;
    out.width = float(found->width) / 1000.0f;
    size_t at = 0;
    for (size_t k = 0; k < found->first; ++k) at += kRings[k];
    for (size_t k = found->first; k < size_t(found->first) + found->rings; ++k) {
        std::vector<SignPoint>& ring = out.rings.emplace_back();
        for (size_t i = 0; i < kRings[k]; ++i, ++at) ring.push_back({float(kPoints[at][0]) / 1000.0f, float(kPoints[at][1]) / 1000.0f});
    }
    return out;
}

} // namespace ae
"""
    (ROOT / "src/core/sign_letters.cpp").write_text(out, encoding="utf-8")
    print(len(letters), "letters,", len(points), "points")
    assert max(rings) < 256 and len(rings) < 256


if __name__ == "__main__":
    main()
