#include "core/shollow_fire.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <thread>

namespace ae {

namespace {

float smoothstep(float a, float b, float x) {
    const float u = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
    return u * u * (3.0f - 2.0f * u);
}

// Smooth noise from 0 to 1, that comes back every kNoise in both directions.
constexpr int kNoise = 64;
struct Noise {
    std::array<float, size_t(kNoise * kNoise)> v{};
    Noise() {
        uint32_t seed = 20821;
        for (float& one : v) {
            seed = seed * 1664525u + 1013904223u;
            one = float(seed >> 8) / float(1 << 24);
        }
    }
    float operator()(float x, float y) const {
        const int ix = int(x + 1024.0f) - 1024, iy = int(y + 1024.0f) - 1024; // rounded down, for what is asked here
        const float ax = x - float(ix), ay = y - float(iy), u = ax * ax * (3.0f - 2.0f * ax), w = ay * ay * (3.0f - 2.0f * ay);
        const int x0 = ix & (kNoise - 1), y0 = iy & (kNoise - 1), x1 = (x0 + 1) & (kNoise - 1), y1 = (y0 + 1) & (kNoise - 1);
        const auto at = [&](int i, int j) { return v[size_t(j * kNoise + i)]; };
        const float top = at(x0, y0) + (at(x1, y0) - at(x0, y0)) * u, low = at(x0, y1) + (at(x1, y1) - at(x0, y1)) * u;
        return top + (low - top) * w;
    }
};
const Noise& noise() {
    static const Noise n;
    return n;
}
// How far a noise has gone at this speed, exact however long the game lasts.
float gone(double t, double speed) { return float(std::fmod(t * speed, double(kNoise))); }

struct Glow { // what a heat gives, and how much it hides what is behind
    std::array<float, 3> light{};
    float hides = 0.0f;
};
constexpr int kGlows = 256;
const std::array<Glow, size_t(kGlows) + 1>& glows() {
    static const auto all = [] {
        std::array<Glow, size_t(kGlows) + 1> g{};
        for (int i = 0; i <= kGlows; ++i) {
            const float h = float(i) / float(kGlows);
            g[size_t(i)].light = {255.0f * smoothstep(0.02f, 0.42f, h), 238.0f * std::pow(smoothstep(0.16f, 0.95f, h), 1.15f), 190.0f * std::pow(smoothstep(0.62f, 1.05f, h), 1.4f)};
            g[size_t(i)].hides = smoothstep(0.03f, 0.45f, h) * 0.94f;
        }
        return g;
    }();
    return all;
}

} // namespace

ShollowFire::ShollowFire() : workers_(std::clamp(int(std::thread::hardware_concurrency()) - 1, 0, 3)) {}

void ShollowFire::in_bands(int from, int to, const std::function<void(int, int)>& fn) const {
    const int bands = workers_.width();
    workers_.run(bands, [&](int i) { fn(from + (to - from) * i / bands, from + (to - from) * (i + 1) / bands); });
}

void ShollowFire::start(int x, int y, int w, int h) {
    x_ = x;
    y_ = y;
    w_ = w * kFine;
    h_ = h * kFine;
    heat_.assign(size_t(w_) * size_t(h_), 0.0f);
    burns_.assign(heat_.size(), 0.0f);
}

void ShollowFire::burn(int x, int y, float heat) {
    const int px = (x - x_) * kFine, py = (y - y_) * kFine;
    if (px < 0 || py < 0 || px >= w_ || py >= h_) return;
    for (int j = 0; j < kFine; ++j)
        for (int i = 0; i < kFine; ++i) {
            float& b = burns_[size_t(py + j) * size_t(w_) + size_t(px + i)];
            b = std::max(b, heat);
        }
}

void ShollowFire::rise(double t, float high) {
    const Noise& n = noise();
    const float cool = 1.0f / (high * float(kFine));
    const float up = gone(t, 0.105), up_fine = gone(t, 0.23), up_wind = gone(t, 0.060);
    std::vector<float> now(size_t(w_), 0.0f), below(now);
    const int last = std::max(0, h_ - int(2.0f * high * float(kFine))); // nothing gets higher
    for (int y = h_ - 1; y >= last; --y) {
        const float gy = float(y_) + float(y) / float(kFine);
        for (int x = 0; x < w_; ++x) {
            const float gx = float(x_) + float(x) / float(kFine);
            // The wind: slow and wide, then quick and short.
            const float wind = 1.5f * (n(gx / 21.0f + 7.3f, gy / 26.0f + up_wind) - 0.5f) + 1.1f * (n(gx / 7.0f, gy / 12.0f + up + 31.0f) - 0.5f);
            const float from = std::clamp(float(x) - wind, 1.0f, float(w_ - 3));
            const int i = int(from);
            const float u = from - float(i);
            const float here = below[size_t(i)] + (below[size_t(i + 1)] - below[size_t(i)]) * u;
            const float around = 0.5f * (below[size_t(i - 1)] + below[size_t(i + 2)]);
            // Gaps where it cools fast, tongues where it does not.
            const float a = n(gx / 6.0f + 13.0f, gy / 21.0f + up), b = n(gx / 3.2f + 40.0f, gy / 11.0f + up_fine);
            const float gap = 0.62f * a + 0.38f * b;
            const float left = here * 0.86f + around * 0.14f - cool * (0.40f + 9.0f * gap * gap * gap);
            now[size_t(x)] = std::max(burns_[size_t(y) * size_t(w_) + size_t(x)], std::max(0.0f, left));
        }
        float* line = &heat_[size_t(y) * size_t(w_)];
        for (int x = 0; x < w_; ++x) line[x] = std::max(line[x], now[size_t(x)]);
        std::swap(now, below);
    }
}

void ShollowFire::breath(double t, float x, float top, float bottom, bool ground) {
    const Noise& n = noise();
    const float down = gone(t, 0.30), down_wide = gone(t, 0.17), down_fine = gone(t, 0.58);
    const int y0 = std::max(0, int((top - float(y_)) * float(kFine))), y1 = std::min(h_, int((bottom - float(y_)) * float(kFine)));
    constexpr float kReach = 30.0f; // no flame farther from the middle
    const int x0 = std::max(0, int((x - kReach - float(x_)) * float(kFine))), x1 = std::min(w_, int((x + kReach - float(x_)) * float(kFine)));
    in_bands(y0, y1, [&](int one, int other) {
        for (int y = one; y < other; ++y) {
            const float gy = float(y_) + float(y) / float(kFine), since = gy - top, left = bottom - gy;
            const float opens = smoothstep(0.0f, 42.0f, since), out = ground ? 0.0f : std::clamp(1.0f - left / 30.0f, 0.0f, 1.0f);
            const float sway = opens * (8.0f * (n(3.5f, gy / 40.0f - down_wide) - 0.5f) + 4.0f * (n(9.5f, gy / 17.0f - down) - 0.5f));
            // It swells and thins out as it falls, and flattens on the ground.
            const float swell = 0.78f + 0.5f * n(14.5f, gy / 24.0f - down);
            const float wide = 3.4f + (13.0f * swell - 3.4f) * opens + (ground ? 7.0f * smoothstep(26.0f, 0.0f, left) : 0.0f);
            const float close = smoothstep(-3.0f, 2.0f, since);
            for (int px = x0; px < x1; ++px) {
                const float gx = float(x_) + float(px) / float(kFine), off = gx - x - sway;
                const float side = std::abs(off) / wide;
                if (side > 1.75f) continue;
                const float r = std::sqrt(side * side + out * out);
                // Curls: the turbulence is itself bent, more so near the edges.
                const float bend = 5.0f * (n(gx / 9.0f + 25.0f, gy / 13.0f - down) - 0.5f) * std::min(1.0f, side + 0.3f);
                const float a = n((off + bend) / 6.5f + 17.0f, (gy + 1.5f * bend) / 19.0f - down), b = n((off - bend) / 2.8f + 3.0f, gy / 9.5f - down_fine);
                const float veins = 0.62f * a + 0.38f * b;
                const float h = close * (1.27f - 0.62f * r * r - 1.22f * veins * (0.55f + 0.55f * r));
                if (h <= 0.0f) continue;
                float& to = heat_[size_t(y) * size_t(w_) + size_t(px)];
                to = std::max(to, std::min(1.0f, h));
            }
        }
    });
}

void ShollowFire::settle(double t, float left, float right, float ground) {
    const Noise& n = noise();
    const float slow = gone(t, 0.05), middle = (left + right) / 2.0f, half = std::max(1.0f, (right - left) / 2.0f);
    for (int px = 0; px < w_; ++px) {
        const float gx = float(x_) + float(px) / float(kFine), off = (gx - middle) / half, round = std::sqrt(std::max(0.0f, 1.0f - off * off));
        const float foot = ground - 7.0f + 6.0f * round + 3.0f * (n(gx / 5.0f, slow) - 0.5f);
        for (int y = std::max(0, h_ - 14 * kFine); y < h_; ++y)
            heat_[size_t(y) * size_t(w_) + size_t(px)] *= std::clamp((foot - float(y_) - float(y) / float(kFine)) / 4.0f, 0.0f, 1.0f);
    }
}

float ShollowFire::heat(int x, int y) const {
    const int px = (x - x_) * kFine, py = (y - y_) * kFine;
    return px < 0 || py < 0 || px >= w_ || py >= h_ ? 0.0f : heat_[size_t(py) * size_t(w_) + size_t(px)];
}

void ShollowFire::paint(int k, int w, int h, std::vector<uint32_t>& out) const {
    const auto& glow = glows();
    const float step = float(kFine) / float(k);
    const int left = std::max(0, x_ * k), right = std::min(w, (x_ + w_ / kFine) * k);
    in_bands(std::max(0, y_ * k), std::max(0, std::min(h, (y_ + h_ / kFine) * k)), [&](int one, int other) {
        int line = -1, first = 0, last = 0;
        for (int y = one; y < other; ++y) {
            const float fy = std::clamp((float(y - y_ * k) + 0.5f) * step - 0.5f, 0.0f, float(h_ - 1) - 0.001f);
            const int iy = std::min(int(fy), h_ - 2);
            const float v = fy - float(iy);
            const float *a = &heat_[size_t(iy) * size_t(w_)], *b = a + w_;
            if (iy != line) { // only where there is some
                line = iy;
                first = 0;
                last = w_;
                while (first < last && a[first] <= 0.0f && b[first] <= 0.0f) ++first;
                while (last > first && a[last - 1] <= 0.0f && b[last - 1] <= 0.0f) --last;
            }
            if (first == last) continue;
            const int from = std::max(left, x_ * k + (first - 1) * k / kFine), to_x = std::min(right, x_ * k + (last + 1) * k / kFine + 1);
            for (int x = from; x < to_x; ++x) {
                const float fx = std::clamp((float(x - x_ * k) + 0.5f) * step - 0.5f, 0.0f, float(w_ - 1) - 0.001f);
                const int ix = std::min(int(fx), w_ - 2);
                const float u = fx - float(ix);
                const float up = a[ix] + (a[ix + 1] - a[ix]) * u, low = b[ix] + (b[ix + 1] - b[ix]) * u, hot = up + (low - up) * v;
                if (hot <= 0.02f) continue;
                const Glow& g = glow[size_t(std::min(hot, 1.0f) * float(kGlows))];
                uint32_t& to = out[size_t(y) * size_t(w) + size_t(x)];
                const auto part = [&](int shift, float light) {
                    const float under = float(to >> shift & 255);
                    return uint32_t(std::min(255.0f, under * (1.0f - g.hides) + light * std::max(g.hides, 0.25f))) << shift;
                };
                to = part(16, g.light[0]) | part(8, g.light[1]) | part(0, g.light[2]);
            }
        }
    });
}

void ShollowFire::embers(double t, float x, float y, float wide, float high, int many, int k, int w, int h, std::vector<uint32_t>& out) {
    for (int i = 0; i < many; ++i) {
        const double life = 30.0 + double(i * 7 % 19), at = t / life + double(i) * 0.37;
        const float u = float(at - std::floor(at));
        uint32_t seed = (uint32_t(int64_t(std::floor(at))) * 0x9E3779B1u) ^ (uint32_t(i + 1) * 0x85EBCA77u);
        const auto random = [&] {
            seed = seed * 1664525u + 1013904223u;
            return float(seed >> 8) / float(1 << 24);
        };
        random();
        const float side = 2.0f * random() - 1.0f, bend = 2.0f * random() - 1.0f, far = 0.45f + 0.55f * random(), phase = 6.28f * random();
        const float px = (x + side * wide + bend * 12.0f * u + 2.5f * std::sin(phase + 9.0f * u)) * float(k), py = (y - high * far * u) * float(k);
        const float bright = std::min(1.0f, 6.0f * u) * (1.0f - u), r = (0.5f + 0.7f * (1.0f - u)) * float(k), halo = 3.2f * r;
        for (int j = std::max(0, int(py - halo)); j <= std::min(h - 1, int(py + halo)); ++j)
            for (int l = std::max(0, int(px - halo)); l <= std::min(w - 1, int(px + halo)); ++l) {
                const float d = std::hypot(float(l) + 0.5f - px, float(j) + 0.5f - py);
                const float v = bright * (std::clamp(r - d + 0.5f, 0.0f, 1.0f) + 0.30f * std::pow(std::max(0.0f, 1.0f - d / halo), 2.0f));
                if (v <= 0.0f) continue;
                uint32_t& to = out[size_t(j) * size_t(w) + size_t(l)];
                const auto part = [&](int shift, float light) { return uint32_t(std::min(255.0f, float(to >> shift & 255) + light * v)) << shift; };
                to = part(16, 255.0f) | part(8, 165.0f - 70.0f * u) | part(0, 60.0f * (1.0f - u));
            }
    }
}

} // namespace ae
