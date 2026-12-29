#include "core/shollow_flames.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace ae {

namespace {

// The bezel's flames, as tools/widen_shollow.py drew them: three rows, the
// nearest last. Their foot, height, half width, bends, and how far they are
// from the end of the fire (1: far).
struct Tongue {
    int row;
    float x, high, wide, bend, lean, far;
};
constexpr Tongue kTongues[] = {
    {0, -38, 399, 60, 60, 21, 1.00f}, {0, 56, 541, 54, -32, 56, 1.00f}, {0, 191, 666, 70, -36, 56, 1.00f}, {0, 278, 438, 55, -45, 42, 1.00f},
    {0, 357, 717, 54, 48, -29, 1.00f}, {0, 499, 522, 64, -59, -36, 1.00f}, {0, 577, 439, 72, -56, 52, 1.00f}, {0, 667, 380, 70, -43, -79, 1.00f},
    {0, 806, 537, 55, -55, -65, 1.00f}, {0, 894, 378, 64, -56, 21, 1.00f}, {0, 1004, 300, 59, 54, 40, 0.94f}, {0, 1122, 354, 54, 38, -41, 0.84f},
    {0, 1199, 353, 59, -42, -54, 0.77f}, {0, 1327, 313, 47, 29, 3, 0.65f}, {0, 1438, 275, 39, 20, -36, 0.54f}, {0, 1535, 137, 45, 18, -22, 0.44f},
    {0, 1605, 163, 32, 16, -22, 0.36f}, {0, 1750, 53, 31, 6, 2, 0.17f},
    {1, 14, 297, 62, -43, -38, 1.00f}, {1, 100, 373, 61, 31, -45, 1.00f}, {1, 154, 350, 64, -51, -48, 1.00f}, {1, 285, 433, 53, -40, -67, 1.00f},
    {1, 377, 371, 60, -53, -40, 1.00f}, {1, 427, 323, 49, -31, -38, 1.00f}, {1, 533, 240, 58, 40, 68, 1.00f}, {1, 636, 368, 61, 48, -40, 1.00f},
    {1, 732, 338, 64, 46, 70, 1.00f}, {1, 830, 207, 62, -35, -38, 1.00f}, {1, 893, 274, 62, -36, -16, 1.00f}, {1, 1009, 169, 54, -42, -57, 0.94f},
    {1, 1088, 149, 46, 49, 63, 0.87f}, {1, 1182, 145, 50, 37, 45, 0.79f}, {1, 1286, 121, 40, -37, -17, 0.69f}, {1, 1393, 183, 38, -21, 11, 0.59f},
    {1, 1467, 143, 32, 18, -36, 0.51f}, {1, 1567, 89, 37, -16, -8, 0.40f}, {1, 1654, 74, 25, -10, -16, 0.30f}, {1, 1730, 49, 22, -10, 14, 0.20f},
    {2, 24, 122, 54, 33, 55, 1.00f}, {2, 124, 127, 42, 52, -3, 1.00f}, {2, 168, 196, 54, 32, -73, 1.00f}, {2, 273, 216, 56, 51, 28, 1.00f},
    {2, 374, 175, 42, 41, 58, 1.00f}, {2, 442, 111, 56, -55, -71, 1.00f}, {2, 538, 124, 40, 51, -37, 1.00f}, {2, 605, 207, 41, -49, -30, 1.00f},
    {2, 671, 185, 52, -44, -18, 1.00f}, {2, 785, 79, 41, -33, -63, 1.00f}, {2, 863, 123, 51, 53, 32, 1.00f}, {2, 922, 83, 51, 56, 52, 1.00f},
    {2, 1008, 132, 40, 52, 18, 0.94f}, {2, 1128, 117, 49, -32, -3, 0.83f}, {2, 1217, 119, 33, 31, 17, 0.75f}, {2, 1270, 117, 43, -30, -28, 0.71f},
    {2, 1351, 61, 36, 36, 0, 0.63f}, {2, 1451, 52, 38, 23, -29, 0.53f}, {2, 1522, 70, 27, 21, 21, 0.45f}, {2, 1621, 51, 25, 18, 17, 0.34f},
};
constexpr float kShade = 24.0f;    // how far a flame darkens what is behind
constexpr float kNone = -1000.0f;
constexpr double kTurn = 6.283185307179586;

float smoothstep(float a, float b, float x) {
    const float u = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
    return u * u * (3.0f - 2.0f * u);
}

float random(uint32_t n) { // 0 to 1, always the same for a number
    n = (n ^ (n >> 15)) * 0x2C1B3C6Du;
    n = (n ^ (n >> 12)) * 0x297A2D39u;
    return float((n ^ (n >> 15)) >> 8) / float(1 << 24);
}

// Exact however long the game lasts.
float wave(double t, double frames, float ahead) { return float(std::sin(std::fmod(t / frames, 1.0) * kTurn + double(ahead))); }

// Good enough for a wavy line, and quick.
float sine(float a) {
    static const auto all = [] {
        std::array<float, 1024> v{};
        for (size_t i = 0; i < v.size(); ++i) v[i] = float(std::sin(double(i) * kTurn / 1024.0));
        return v;
    }();
    return all[size_t(int(a * 162.97466f + 1048576.0f) & 1023)];
}

// Deeper of the two, joined without a crease.
float joined(float a, float b) {
    constexpr float kSoft = 26.0f;
    const float h = std::max(0.0f, 1.0f - std::abs(a - b) / kSoft);
    return std::max(a, b) + h * h * kSoft * 0.25f;
}

} // namespace

// Into row_: how deep each pixel is inside this tongue, from its foot to its
// tip. Its points climb: on a line of the picture there is one middle, one
// width, and the distance to the edge follows from how it leans there.
void ShollowFlames::trace(const Point* points, int n, float scale, std::vector<float>& row) const {
    const float unit = 1.0f / scale;
    const Point tip = points[n - 1];
    const int top = std::clamp(int((tip.y - kShade - kTop) * scale), 0, h_), low = std::clamp(int((points[0].y + kShade - kTop) * scale), 0, h_);
    int i = 0;
    for (int y = low - 1; y >= top; --y) {
        const float gy = kTop + (float(y) + 0.5f) * unit;
        float middle = tip.x, wide = tip.r, lean = 1.0f, over = 0.0f;
        if (gy > points[0].y) {
            middle = points[0].x;
            wide = points[0].r;
            over = gy - points[0].y;
        } else if (gy >= tip.y) {
            while (i + 2 < n && points[i + 1].y > gy) ++i;
            const Point &a = points[i], &b = points[i + 1], &before = points[std::max(0, i - 1)], &after = points[std::min(n - 1, i + 2)];
            const float u = std::clamp((a.y - gy) / std::max(1e-3f, a.y - b.y), 0.0f, 1.0f);
            const float go = 0.5f * (b.x - before.x), come = 0.5f * (after.x - a.x), c3 = 2.0f * (a.x - b.x) + go + come, c2 = 3.0f * (b.x - a.x) - 2.0f * go - come;
            middle = a.x + u * (go + u * (c2 + u * c3));
            wide = a.r + (b.r - a.r) * u;
            const float slope = (go + u * (2.0f * c2 + 3.0f * u * c3)) / std::max(1e-3f, a.y - b.y);
            lean = 1.0f / std::sqrt(1.0f + slope * slope);
        } else {
            over = tip.y - gy;
        }
        const float out = (wide + kShade) / lean;
        const int left = std::clamp(int((middle - out - kLeft) * scale), 0, w_), right = std::clamp(int((middle + out - kLeft) * scale) + 1, 0, w_);
        float* line = &row[size_t(y) * size_t(w_)];
        for (int x = left; x < right; ++x) {
            const float d = wide - std::abs(kLeft + (float(x) + 0.5f) * unit - middle) * lean - over;
            line[x] = line[x] > -kShade ? joined(line[x], d) : d;
        }
    }
}

// The row's flames over what is behind: the bezel's own way with gold, a black
// line, dark red, then gold with a white vein, all of it round.
void ShollowFlames::lay(int row, float scale, double t, std::vector<uint32_t>& out) const {
    const float unit = 1.0f / scale, soft = 0.6f * unit;
    const float up = float(std::fmod(t * 1.6, 1000.0 * kTurn)); // the veins climb, in units
    for (int y = 0; y < h_; ++y) {
        const float* line = &rows_[size_t(row)][size_t(y) * size_t(w_)];
        const float* nearer[2] = {nullptr, nullptr};
        for (int n = row + 1; n < kRows; ++n) nearer[n - row - 1] = &rows_[size_t(n)][size_t(y) * size_t(w_)];
        const float *above = y > 0 ? line - w_ : line, *below = y + 1 < h_ ? line + w_ : line;
        const float gy = kTop + float(y) * unit + up, wy = sine(gy * 0.052f), wy2 = sine(gy * 0.021f + 1.3f);
        for (int x = 0; x < w_; ++x) {
            const float d = line[x];
            if (d <= -kShade || (nearer[0] && nearer[0][x] > soft) || (nearer[1] && nearer[1][x] > soft)) continue; // nothing, or hidden
            uint32_t& to = out[size_t(y) * size_t(w_) + size_t(x)];
            if (d < -soft) { // the shadow it throws, and the gap round it
                const float dark = d > -8.0f ? 1.0f : 0.72f * smoothstep(-kShade, -8.0f, d);
                const float keep = 1.0f - dark;
                const auto part = [&](int shift, float much) { return uint32_t(float(to >> shift & 255) * much) << shift; };
                // The bezel behind gets darker as the flames do.
                const float a = float(to >> 24) + (255.0f - float(to >> 24)) * dark;
                to = uint32_t(a) << 24 | part(16, std::min(1.0f, keep + 0.30f * (d < -8.0f))) | part(8, keep) | part(0, keep);
                continue;
            }
            const float cover = std::clamp((d + soft) / (2.0f * soft), 0.0f, 1.0f);
            const auto band = [&](float from) { return std::clamp((d - from) / (2.0f * soft) + 0.5f, 0.0f, 1.0f); };
            float r = 224, g = 191, b = 0, white = 0;
            const auto over = [&](float much, float nr, float ng, float nb) {
                r += (nr - r) * much;
                g += (ng - g) * much;
                b += (nb - b) * much;
            };
            over(band(6.5f), 0, 0, 0);
            if (d > 10.0f) {
                const float gx = float(x) * unit;
                const float n = 9.0f * (sine(gx * 0.043f + 1.7f * wy) * wy2 + 0.5f * sine(gx * 0.097f + 2.1f * wy2) * wy);
                over(band(12.0f), 128, 14, 0);
                const float heart = d + 0.6f * n;
                const auto rim = [&](float from) { return std::clamp((heart - from) / (2.0f * soft) + 0.5f, 0.0f, 1.0f); };
                over(rim(24.0f), 236, 178, 0);
                white = rim(41.0f) * (1.0f - rim(50.0f));
                over(white, 255, 250, 225);
                over(smoothstep(50.0f, 80.0f, heart), 255, 205, 40);
            }
            // Round: lit from above and from the left, as the rest of the bezel.
            const float left = x > 0 ? line[x - 1] : d, right = x + 1 < w_ ? line[x + 1] : d;
            const float dx = std::clamp((right - left) * 0.5f * scale, -1.0f, 1.0f), dy = std::clamp((below[x] - above[x]) * 0.5f * scale, -1.0f, 1.0f);
            const auto slope = [](float at, float wide) {
                const float c = 1.0f - std::clamp(at / wide, 0.04f, 1.0f);
                return c / std::sqrt(1.0f - c * c);
            };
            const float steep = std::min(2.4f, 0.8f * slope(d, 48.0f) + (d < 8.0f ? 0.7f * slope(d, 8.0f) : d > 12.0f ? 0.7f * slope(d - 12.0f, 26.0f) : 0.0f));
            const float lit = std::clamp((0.46f * dx * steep + 0.66f * dy * steep + 0.62f) / std::sqrt(1.0f + steep * steep), 0.0f, 1.0f);
            const float much = (0.34f + 0.80f * lit) * (1.0f - 0.7f * white) + 0.7f * white;
            float shine = lit * lit;
            shine *= shine;
            shine *= shine * lit * lit * (1.0f - white) * (r > 60.0f ? 1.0f : 0.0f);
            const float under = 1.0f - cover;
            const auto part = [&](int shift, float c) { return uint32_t(std::clamp(float(to >> shift & 255) * under + c * cover, 0.0f, 255.0f)) << shift; };
            to = 255u << 24 | part(16, r * much + 80.0f * shine) | part(8, g * much + 72.0f * shine) | part(0, b * much + 60.0f * shine);
        }
    }
}

void ShollowFlames::draw(double t, float scale, float heat, std::vector<uint32_t>& out, int& w, int& h) {
    w = w_ = std::max(1, int(std::ceil(kWide * scale)));
    h = h_ = std::max(1, int(std::ceil((kBottom - kTop) * scale)));
    out.assign(size_t(w) * size_t(h), 0);
    constexpr int kPoints = 15;
    std::array<Point, size_t(kPoints)> line;
    for (int row = 0; row < kRows; ++row) {
        std::vector<float>& deep_in = rows_[size_t(row)];
        deep_in.assign(out.size(), kNone);
        uint32_t n = 0;
        for (const Tongue& g : kTongues) {
            ++n;
            if (g.row != row) continue;
            const auto chance = [&](uint32_t i) { return random(n * 97u + i); };
            // The low ones are quick, the high ones slower.
            const double beat = (46.0 + 0.055 * double(g.high)) * (0.85 + 0.3 * double(chance(1)));
            const float ahead = float(kTurn) * chance(2), ahead2 = float(kTurn) * chance(3);
            const float grown = 1.0f + 0.13f * wave(t, beat * 1.9, ahead) + 0.09f * wave(t, beat * 0.83, ahead2) + heat * (0.32f + 0.10f * wave(t, beat * 0.5, ahead));
            const float high = g.high * grown, swing = std::min(46.0f, 0.13f * high + 8.0f) * (1.0f + 0.35f * heat);
            for (int i = 0; i < kPoints; ++i) {
                const float u = float(i) / float(kPoints - 1), up = u * u * (3.0f - 2.0f * u);
                // Half of its drawn shape, half a wave that climbs it.
                const float drawn = g.bend * std::sin(u * 6.6f) * (1.0f - 0.35f * u) + 0.4f * g.lean * up;
                const float climbs = swing * std::pow(u, 0.8f) * (wave(t, beat, ahead - 5.6f * u) + 0.4f * wave(t, beat * 0.57, ahead2 - 9.5f * u));
                const float narrow = u < 0.38f ? 1.15f - 0.29f * u / 0.38f : u < 0.75f ? 0.86f - 0.46f * (u - 0.38f) / 0.37f : 0.40f * (1.0f - (u - 0.75f) / 0.25f);
                line[size_t(i)] = {g.x + 0.62f * drawn + climbs, kBottom + 30.0f - (high + 30.0f) * u, g.wide * narrow + 0.4f};
            }
            trace(line.data(), kPoints, scale, deep_in);
            // Now and then its tip comes off, climbs and goes out.
            if (row == 2 || g.far < 0.5f) continue;
            const double every = beat * (1.6 + 1.2 * double(chance(4)));
            const double turns = t / every + double(chance(5));
            const uint32_t which = uint32_t(int64_t(std::floor(turns)));
            const float age = float(turns - std::floor(turns)) * 1.25f;
            const auto one = [&](uint32_t i) { return random((n * 131u + i) ^ which * 0x9E3779B1u); };
            if (age >= 1.0f || one(1) > 0.42f + 0.4f * heat) continue;
            const float rises = (150.0f + 170.0f * one(2)) * (1.0f + 0.5f * heat) * age, size = 13.0f * g.far * smoothstep(0.0f, 0.12f, age) * (1.0f - smoothstep(0.55f, 1.0f, age));
            if (size < 3.5f) continue;
            const float x = g.x + 0.4f * g.lean + 26.0f * (one(3) - 0.5f) * (1.0f + 3.0f * age), y = kBottom - g.high * 1.06f - 20.0f - rises;
            const float bow = (one(4) < 0.5f ? -1.0f : 1.0f) * 13.0f * std::cos(5.0f * age);
            const std::array<Point, 5> spark{{{x + 6, y + 48, 0.4f}, {x + 0.8f * bow, y + 28, 0.62f * size}, {x + bow, y + 10, size}, {x + 0.6f * bow, y - 16, 0.55f * size}, {x - 0.2f * bow, y - 44, 0.4f}}};
            trace(spark.data(), int(spark.size()), scale, deep_in);
        }
        // The bed they come out of: no hole down there.
        if (row > 0)
            for (int y = std::max(0, h_ - int(110.0f * scale)); y < h_; ++y) {
                const float deep = kTop + (float(y) + 0.5f) / scale - kBottom;
                float* across = &deep_in[size_t(y) * size_t(w_)];
                for (int x = 0; x < w_; ++x) {
                    const float gx = float(x) / scale, end = std::clamp((1760.0f - gx) / 900.0f, 0.0f, 1.0f);
                    const float d = deep + (row == 1 ? 74.0f : 52.0f) * std::sqrt(end) + 9.0f * sine(gx * 0.021f + float(row)) - 6.0f;
                    if (end > 0.0f) across[x] = joined(across[x], d);
                }
            }
    }
    for (int row = 0; row < kRows; ++row) lay(row, scale, t, out);
}

} // namespace ae
