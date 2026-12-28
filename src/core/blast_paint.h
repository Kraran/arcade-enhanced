// What the explosions of Spiders and Satan's Hollow are painted with, in a
// picture or around it (see spill.h): balls of fire and shock waves that hide
// what is behind them.
#pragma once

#include "spill.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace ae::blast_paint {

struct Rgb {
    float r, g, b;
};
inline Rgb rgb(uint32_t c) { return {float(c >> 16 & 255), float(c >> 8 & 255), float(c & 255)}; }
inline Rgb mix(Rgb a, Rgb b, float u) { return {a.r + (b.r - a.r) * u, a.g + (b.g - a.g) * u, a.b + (b.b - a.b) * u}; }
inline uint32_t clip(float v) { return uint32_t(std::clamp(v, 0.0f, 255.0f)); }

// Covers: s 1 hides what is under.
inline void cover(SpillCanvas& c, int x, int y, Rgb own, float s) {
    uint32_t& p = c.at(x, y);
    s = std::clamp(s, 0.0f, 1.0f);
    const Rgb q = mix(rgb(p), own, s);
    const float hides = float(p >> 24);
    p = (c.layer ? clip(hides + (255.0f - hides) * s) << 24 : 0u) | clip(q.r) << 16 | clip(q.g) << 8 | clip(q.b);
}

// A soft ball that hides what is behind.
inline void ball(SpillCanvas& c, float cx, float cy, float r, Rgb own, float s) {
    int x0, y0, x1, y1;
    if (r <= 0.0f || s <= 0.0f || !c.cut(cx, cy, r, x0, y0, x1, y1)) return;
    for (int y = y0; y <= y1; ++y)
        for (int x = x0; x <= x1; ++x) {
            const float dx = float(x) + 0.5f - cx, dy = float(y) + 0.5f - cy, q = 1.0f - (dx * dx + dy * dy) / (r * r);
            if (q > 0.0f) cover(c, x, y, own, std::min(1.0f, 1.6f * q) * s);
        }
}

// The shock wave: a thin circle.
inline void ring(SpillCanvas& c, float cx, float cy, float r, float wide, Rgb own, float s) {
    int x0, y0, x1, y1;
    if (!c.cut(cx, cy, r + wide, x0, y0, x1, y1)) return;
    const float in = std::max(0.0f, r - wide), out = r + wide;
    for (int y = y0; y <= y1; ++y)
        for (int x = x0; x <= x1; ++x) {
            const float dx = float(x) + 0.5f - cx, dy = float(y) + 0.5f - cy, d2 = dx * dx + dy * dy;
            if (d2 > in * in && d2 < out * out) cover(c, x, y, own, (1.0f - std::abs(std::sqrt(d2) - r) / wide) * s);
        }
}

// How far something thrown at speed 1 has gone after `age` frames, the air slowing it down.
inline float thrown(float age, float drag) { return (1.0f - std::exp(-drag * age)) / drag; }

} // namespace ae::blast_paint
