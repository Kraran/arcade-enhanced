#include "core/bezel_walls.h"

#include <algorithm>
#include <cmath>

namespace ae {

namespace {

using Side = BezelMirror::Side;

// The shapes are those of tools/relief_*.py, in the pixels of each drawing.
// left (top, foot), right (top, foot), top, foot; corner; bulge across, up.
constexpr BezelWalls kWalls[] = {
    {"Scramble_21:9", "scramble_hd", 7044, 3019, 2786, 607, 1486, 1981,
     {2770, 2770, 4288, 4288, 590, 2624, 0, 0, 0}, {2630, 2630, 4434, 4434, 468, 2852, 0, 0, 0}, 1.0f, 0.0f},
    {"Frogger_21:9", "frogger_hd", 6123, 2624, 2288, 274, 1584, 2112,
     {2276, 2276, 3884, 3884, 262, 2398, 46, 0, 0}, {2205, 2205, 3955, 3955, 182, 2479, 122, 0, 0}},
    {"Berzerk_21:9", "berzerk_hd", 8000, 3429, 2756, 788, 2520, 1890,
     {2732, 2732, 5300, 5300, 764, 2702, 0, 0, 0}, {2536, 2536, 5480, 5480, 576, 2894, 0, 0, 0}},
    {"Donkey_Kong_21:9", "dkong_hd", 8000, 3429, 3174.5f, 626, 1641, 2188,
     {2700, 2866, 5290, 5132, 586, 2852, 160, 0, 0}, {2608, 2774, 5382, 5224, 494, 2944, 220, 0, 0}, 0.75f},
    {"Galaga_21:9", "galaga_hd", 8000, 3429, 3047, 676, 1888, 2518,
     {3000, 3000, 4982, 4982, 668, 3203, 80, 0, 0}, {2944, 2944, 5038, 5038, 612, 3259, 136, 0, 0}},
    {"Galaxian_21:9", "galaxian_hd", 4096, 1755, 1519, 295.3f, 1066.2f, 1421.8f,
     {1517.5f, 1517.5f, 2583.5f, 2583.5f, 295, 1717, 92, 0, 0}, {1479.5f, 1479.5f, 2621.5f, 2621.5f, 257, 1755, 130, 0, 0}},
    {"Gorf_21:9", "gorf_hd", 8000, 3429, 3022.5f, 479, 1952, 2602,
     {3022.5f, 3022.5f, 4974.5f, 4974.5f, 479, 3081, 240, 52, 52}, {2910.5f, 2910.5f, 5086.5f, 5086.5f, 402, 3158, 300, 41.6f, 41.6f}},
    {"Phoenix_21:9", "phoenix_hd", 3738, 1602, 1314.5f, 62, 1107, 1478,
     {1314.5f, 1314.5f, 2421.5f, 2421.5f, 62, 1540, 34, 0, 0}, {1266.5f, 1266.5f, 2469.5f, 2469.5f, 14, 1588, 62, 0, 0}},
    {"Satans_Hollow_21:9", "shollow_hd", 7768, 3329, 2904, 358, 1960, 2613,
     {2904, 2904, 4864, 4864, 358, 2971, 68, 0, 0}, {2792, 2792, 4976, 4976, 252, 3077, 152, 0, 0}},
    {"Spiders_21:9", "spiders_hd", 8684, 3722, 3385, 785, 1930, 2574,
     {3337, 3337, 5363, 5363, 749, 3395, 96, 48, 16}, {3246, 3246, 5454, 5454, 666, 3478, 192, 48, 16}},
    {"Lunar_Module_21:9", "llander_hd", 5120, 2160, 1260, 105, 2600, 1950,
     {1260, 1260, 3860, 3860, 105, 2055, 52, 0, 0}, {1225, 1225, 3895, 3895, 71, 2091, 86, 0, 0}},
    {"Moon_Cresta_21:9", "mouncrst_hd", 2128, 912, 872, 374, 384, 512,
     {804, 804, 1325, 1325, 374, 886, 0, 0, 0}, {790, 790, 1343, 1343, 358, 907, 0, 0, 0}, 0.75f},
};

// How far a corner's rounding brings a side in, `along` from the corner.
float rounding(float along, float corner) {
    if (along >= corner) return 0.0f;
    const float left = corner - along;
    return corner - std::sqrt(std::max(0.0f, corner * corner - left * left));
}

constexpr float kHalfWay = 0.29289322f; // 1 - 1 / sqrt(2): the middle of a round corner, over its radius

} // namespace

const BezelWalls* BezelWalls::find(std::string_view view) {
    for (const BezelWalls& w : kWalls)
        if (w.view == view) return &w;
    return nullptr;
}

std::array<float, 2> BezelWalls::on(const Line& l, Side s, float u) const {
    const float high = l.foot - l.top;
    if (s == BezelMirror::Left || s == BezelMirror::Right) {
        const float y0 = l.top + kHalfWay * l.corner + l.bow_y, y1 = l.foot - kHalfWay * l.corner - l.bow_y;
        const float y = y0 + (y1 - y0) * u, down = (y - l.top) / high, off = 2.0f * u - 1.0f;
        const float in = rounding(std::min(y - y0, y1 - y) + kHalfWay * l.corner, l.corner) + l.bow_x * off * off;
        return s == BezelMirror::Left ? std::array{l.left_top + (l.left_foot - l.left_top) * down + in, y}
                                      : std::array{l.right_top + (l.right_foot - l.right_top) * down - in, y};
    }
    const bool top = s == BezelMirror::Top;
    const float far = (kHalfWay * l.corner + l.bow_y) / high, down = top ? far : 1.0f - far; // where it meets them
    const float left = l.left_top + (l.left_foot - l.left_top) * down, right = l.right_top + (l.right_foot - l.right_top) * down;
    const float x0 = left + kHalfWay * l.corner + l.bow_x, x1 = right - kHalfWay * l.corner - l.bow_x;
    const float x = x0 + (x1 - x0) * u, off = 2.0f * u - 1.0f;
    const float in = rounding(std::min(x - x0, x1 - x) + kHalfWay * l.corner, l.corner) + l.bow_y * off * off;
    return {x, top ? l.top + in : l.foot - in};
}

std::array<float, 2> BezelWalls::at(Side s, float u, float v) const {
    const auto a = on(floor, s, u), b = on(rim, s, u);
    return {a[0] + (b[0] - a[0]) * v, a[1] + (b[1] - a[1]) * v};
}

BezelWalls::Rgb BezelWalls::light(const BezelMirror& m, Side s, float u, int deep) const {
    const auto strength = [&](Side w) { return w == BezelMirror::Left || w == BezelMirror::Right ? sides : 1.0f; };
    // The place in the picture that is right before that point of the wall.
    const auto seen = [&](Side w, float at_u) {
        const auto p = on(floor, w, at_u);
        const bool upright = w == BezelMirror::Left || w == BezelMirror::Right;
        const float place = upright ? (p[1] - game_y) / game_high : (p[0] - game_x) / game_wide;
        const float knot = std::clamp(place, 0.0f, 1.0f) * float(m.along(w) - 1);
        const int i = std::min(int(knot), std::max(0, m.along(w) - 2));
        const float f = knot - float(i);
        const Rgb &a = m.at(w, i, deep), &b = m.at(w, std::min(i + 1, m.along(w) - 1), deep);
        // What is beside the picture, not before the wall, is seen less and less.
        const float past = std::max(-place, place - 1.0f), much = strength(w) * std::clamp(1.0f - 5.0f * past, 0.0f, 1.0f);
        Rgb out;
        for (size_t n = 0; n < 3; ++n) out[n] = much * (a[n] + (b[n] - a[n]) * f);
        return out;
    };
    Rgb c = seen(s, u);
    if (floor.corner <= 0.0f) return c;
    const bool upright = s == BezelMirror::Left || s == BezelMirror::Right;
    const float length = upright ? floor.foot - floor.top : floor.right_top - floor.left_top;
    const float round = (1.0f - kHalfWay) * floor.corner / length, end = std::min(u, 1.0f - u);
    if (end >= round) return c;
    const bool first = u < 0.5f; // the corner at the top, or on the left
    const Side other = upright ? (first ? BezelMirror::Top : BezelMirror::Bottom) : (first ? BezelMirror::Left : BezelMirror::Right);
    const bool other_first = upright ? s == BezelMirror::Left : s == BezelMirror::Top;
    const Rgb d = seen(other, other_first ? 0.0f : 1.0f);
    const float mine = 0.5f + 0.5f * end / round;
    for (size_t n = 0; n < 3; ++n) c[n] = c[n] * mine + d[n] * (1.0f - mine);
    return c;
}

} // namespace ae
