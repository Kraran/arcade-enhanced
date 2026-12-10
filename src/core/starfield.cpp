#include "core/starfield.h"

#include <algorithm>
#include <cmath>

namespace ae {

namespace {

// Radii of each plane's stars, in texels, with the share of each size: the
// far plane stays fine, the nearest counts a few big stars.
struct Size {
    double radius, share;
};
const std::vector<Size> kSizes[3] = {
    {{0.6, 0.4}, {1.0, 0.6}},
    {{1.0, 0.4}, {1.5, 0.6}},
    {{1.5, 0.5}, {2.0, 0.35}, {2.8, 0.15}},
};
// Share of each colour: blue, white, yellow, orange red.
constexpr double kHueShares[4] = {0.22, 0.33, 0.27, 0.18};

// A small seeded generator (the sky is the same at every start).
struct Random {
    uint64_t s;
    uint32_t next() {
        s = s * 6364136223846793005ull + 1442695040888963407ull;
        const uint32_t x = uint32_t(((s >> 18) ^ s) >> 27), r = uint32_t(s >> 59);
        return (x >> r) | (x << ((32 - r) & 31));
    }
    double unit() { return next() / 4294967296.0; }
    int range(int lo, int hi) { return lo + int(next() % uint32_t(hi - lo + 1)); }
};

} // namespace

uint32_t ParallaxStars::colour(int hue, int level) {
    // The colours of the spectral types: blue (O, B), white (A, F), yellow
    // (G, K) and orange red (M); no pink or green, absent from the real sky.
    static constexpr double kColours[4][3] = {
        {0.62, 0.73, 1.0}, {0.92, 0.94, 1.0}, {1.0, 0.88, 0.64}, {1.0, 0.60, 0.38}};
    // A light gamma: faint stars stay visible.
    const double i = std::pow(std::clamp(level, 0, 63) / 63.0, 0.75);
    const double* c = kColours[std::clamp(hue, 0, 3)];
    auto ch = [&](double v) { return uint32_t(std::lround(std::clamp(v * i, 0.0, 1.0) * 255.0)); };
    return ch(c[0]) << 16 | ch(c[1]) << 8 | ch(c[2]);
}

ParallaxStars::ParallaxStars() {
    Random random{104729};
    for (int layer = 0; layer < kLayers; ++layer)
        for (int n = 0; n < kCount[size_t(layer)]; ++n) {
            Star s;
            s.layer = uint8_t(layer);
            s.x = int16_t(random.range(0, kTile - 1));
            s.y = int16_t(random.range(0, kTile - 1));
            double roll = random.unit();
            s.hue = 3;
            for (int h = 0; h < 4; ++h) {
                roll -= kHueShares[h];
                if (roll < 0.0) {
                    s.hue = uint8_t(h);
                    break;
                }
            }
            int level = random.range(10, 27) + layer * 16;
            roll = random.unit();
            double radius = kSizes[layer].back().radius;
            for (const Size& z : kSizes[layer]) {
                roll -= z.share;
                if (roll < 0.0) {
                    radius = z.radius;
                    break;
                }
            }
            if (radius >= 2.0) level = std::min(63, level + 6);
            // A full disc whose edge softens over one texel.
            const int reach = int(std::ceil(radius));
            for (int y = -reach; y <= reach; ++y)
                for (int x = -reach; x <= reach; ++x) {
                    const double falloff = std::clamp(radius + 0.5 - std::sqrt(double(x * x + y * y)), 0.0, 1.0);
                    const int v = int(level * falloff + 0.5);
                    if (v > 0) s.dots.push_back({int8_t(x), int8_t(y), uint8_t(v)});
                }
            stars_.push_back(std::move(s));
        }
}

void ParallaxStars::set_time(double seconds) {
    for (size_t l = 0; l < kLayers; ++l) {
        const double p = std::fmod(kSpeed[l] * kReferenceHz * seconds, double(kTile));
        scroll_[l] = int(std::floor(p < 0 ? p + kTile : p)) % kTile;
    }
}

void ParallaxStars::steer(float target, double seconds) {
    const double t = std::clamp(double(target), -1.0, 1.0);
    const double k = 1.0 - std::exp(-kDriftRate * std::max(0.0, seconds));
    for (size_t l = 0; l < kLayers; ++l) {
        drift_[l] += (kDriftTexels[l] * t - drift_[l]) * k;
        drift_px_[l] = int(std::lround(drift_[l]));
    }
}

int ParallaxStars::texel_scale(int screen_lines) { return std::max(1, int(std::floor(screen_lines / 1080.0 + 0.25))); }

void ParallaxStars::render(uint32_t* out, int w, int h, int scale) const {
    static const auto lut = [] {
        std::array<std::array<uint32_t, 64>, 4> t{};
        for (int hue = 0; hue < 4; ++hue)
            for (int level = 0; level < 64; ++level) t[size_t(hue)][size_t(level)] = colour(hue, level);
        return t;
    }();
    std::fill(out, out + size_t(w) * size_t(h), kBackground);
    scale = std::max(1, scale);
    const int tw = (w + scale - 1) / scale, th = (h + scale - 1) / scale;
    auto add = [](uint32_t a, uint32_t b) {
        uint32_t r = std::min(255u, (a >> 16 & 255) + (b >> 16 & 255));
        uint32_t g = std::min(255u, (a >> 8 & 255) + (b >> 8 & 255));
        uint32_t bl = std::min(255u, (a & 255) + (b & 255));
        return r << 16 | g << 8 | bl;
    };
    for (const Star& s : stars_) {
        // The texel of the sky shown at a screen texel p is p + (drift, -scroll):
        // the star moves down with the scroll and against the drift.
        const int sx = ((s.x - drift_px_[s.layer]) % kTile + kTile) % kTile;
        const int sy = ((s.y + scroll_[s.layer]) % kTile + kTile) % kTile;
        for (int oy = sy - kTile; oy < th + 4; oy += kTile)
            for (int ox = sx - kTile; ox < tw + 4; ox += kTile) {
                if (ox < -4 || oy < -4) continue;
                for (const Dot& d : s.dots) {
                    const int tx = ox + d.dx, ty = oy + d.dy;
                    if (tx < 0 || ty < 0 || tx >= tw || ty >= th) continue;
                    const uint32_t c = lut[s.hue][d.level & 63];
                    for (int y = ty * scale; y < std::min(h, (ty + 1) * scale); ++y)
                        for (int x = tx * scale; x < std::min(w, (tx + 1) * scale); ++x) {
                            uint32_t& px = out[size_t(y) * size_t(w) + size_t(x)];
                            px = add(px, c);
                        }
                }
            }
    }
}

} // namespace ae
