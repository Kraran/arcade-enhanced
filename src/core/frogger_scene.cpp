#include "core/frogger_scene.h"

#include "core/blast_paint.h"

#include <algorithm>
#include <cmath>

namespace ae {

using namespace blast_paint;

namespace {

constexpr float kTurn = 6.2831853f;
constexpr int kW = Frogger::kScreenWidth, kH = Frogger::kScreenHeight;
constexpr float kSlopeUnit = 1024.0f; // a slope of 1
constexpr int kSlopeShift = 4;        // to a step of light: 64 steps a unit

struct Dice {
    uint32_t seed;
    float operator()(float from, float to) {
        seed = seed * 1664525u + 1013904223u;
        return from + (to - from) * float(seed >> 8) / float(1 << 24);
    }
};

uint32_t hash(int x, int y, uint32_t seed) {
    uint32_t h = uint32_t(x) * 374761393u + uint32_t(y) * 668265263u + seed * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}
float noise(int x, int y, uint32_t seed) { return float(hash(x, y, seed) >> 8) / float(1 << 24); }

// Soft noise, 0 to 1.
float smooth_noise(float x, float y, uint32_t seed) {
    const int i = int(std::floor(x)), j = int(std::floor(y));
    float u = x - float(i), v = y - float(j);
    u = u * u * (3.0f - 2.0f * u);
    v = v * v * (3.0f - 2.0f * v);
    const float a = noise(i, j, seed), b = noise(i + 1, j, seed), c = noise(i, j + 1, seed), d = noise(i + 1, j + 1, seed);
    return a + (b - a) * u + (c - a + (a - b - c + d) * u) * v;
}
float cloud(float x, float y, uint32_t seed) {
    return 0.55f * smooth_noise(x, y, seed) + 0.3f * smooth_noise(x * 2.1f, y * 2.1f, seed + 1) + 0.15f * smooth_noise(x * 4.3f, y * 4.3f, seed + 2);
}

} // namespace

bool FroggerScene::shows(const Frogger& s) {
    // The bank in the middle, at its left end: texts leave it alone. And the first bay.
    return s.shown_tile(16, 2) == 0x4A && s.shown_tile(16, 3) == 0x48 && s.shown_tile(17, 2) == 0x4B && s.shown_tile(3, 3) == 0x43;
}

// Many small waves that go round the tile, their crests rather across the river's sight.
void FroggerScene::make_waves(Waves& w, int k, float shortest, float longest, int count, float steep, uint32_t seed) {
    const int n = kTile * k;
    Dice dice{seed};
    std::vector<float> sx(size_t(n) * size_t(n), 0.0f), sy(sx.size(), 0.0f), cos_x(size_t(n), 0.0f), sin_x(size_t(n), 0.0f);
    float power = 0.0f;
    for (int i = 0; i < count; ++i) {
        const float length = shortest * std::pow(longest / shortest, dice(0.0f, 1.0f));
        const float angle = kTurn * 0.25f + dice(-1.0f, 1.0f) * dice(0.2f, 1.25f), f = float(kTile) / length;
        const int m = int(std::lround(f * std::cos(angle))), q = int(std::lround(f * std::sin(angle)));
        if (!m && !q) continue;
        const float phase = dice(0.0f, kTurn), size = dice(0.5f, 1.0f), norm = std::sqrt(float(m * m + q * q));
        power += size * size * 0.5f;
        for (int x = 0; x < n; ++x) {
            const float a = kTurn * float(m) * float(x) / float(n) + phase;
            cos_x[size_t(x)] = std::cos(a) * size;
            sin_x[size_t(x)] = std::sin(a) * size;
        }
        const float ax = float(m) / norm, ay = float(q) / norm;
        for (int y = 0; y < n; ++y) {
            const float b = kTurn * float(q) * float(y) / float(n), cb = std::cos(b), sb = std::sin(b);
            float *to_x = &sx[size_t(y) * size_t(n)], *to_y = &sy[size_t(y) * size_t(n)];
            for (int x = 0; x < n; ++x) {
                const float d = cos_x[size_t(x)] * cb - sin_x[size_t(x)] * sb;
                to_x[x] += d * ax;
                to_y[x] += d * ay;
            }
        }
    }
    const float unit = steep * kSlopeUnit / std::sqrt(std::max(power, 1e-6f));
    w.x.resize(sx.size());
    w.y.resize(sy.size());
    for (size_t i = 0; i < sx.size(); ++i) {
        w.x[i] = int16_t(std::clamp(sx[i] * unit, -4000.0f, 4000.0f));
        w.y[i] = int16_t(std::clamp(sy[i] * unit, -4000.0f, 4000.0f));
    }
}

// What a slope of the water shows: the depth where it faces us, the sky where
// it turns away, the sun where it sends it here.
void FroggerScene::make_light() {
    light_.resize(size_t(kLight) * kLight);
    const Rgb deep{4.0f, 32.0f, 62.0f}, shallow{20.0f, 98.0f, 122.0f}, sky{128.0f, 180.0f, 215.0f}, sun{255.0f, 246.0f, 220.0f};
    for (int j = 0; j < kLight; ++j)
        for (int i = 0; i < kLight; ++i) {
            const float x = (float(i) + 0.5f - kLight / 2) / 64.0f, y = (float(j) + 0.5f - kLight / 2) / 64.0f;
            const float up = 1.0f / std::sqrt(1.0f + x * x + y * y);
            Rgb c = mix(deep, shallow, std::clamp(0.42f - 0.75f * y - 0.25f * x, 0.0f, 1.0f)); // the light goes through the far side
            const float away = std::clamp(0.55f * y + 0.35f * std::abs(x) + 0.05f, 0.0f, 1.0f);
            c = mix(c, sky, 0.62f * away * away * 2.0f > 0.6f ? 0.6f : 1.24f * away * away);
            const float dx = x * up - 0.16f, dy = y * up - 0.36f, off = dx * dx + dy * dy;
            c = mix(c, sun, 0.8f * std::exp(-off * 260.0f) + 0.16f * std::exp(-off * 40.0f));
            light_[size_t(j) * kLight + size_t(i)] = clip(c.r) << 16 | clip(c.g) << 8 | clip(c.b);
        }
}

void FroggerScene::make_road(int k, int high, bool lanes, std::vector<uint32_t>& road) {
    const int w = kW * k, h = high * k;
    road.assign(size_t(w) * size_t(h), 0);
    // The stones in the tar: each cell has one, somewhere.
    constexpr float kStone = 0.85f; // game pixels
    // Cracks: lines that wander.
    std::vector<float> crack(road.size(), 0.0f);
    Dice dice{77};
    for (int i = 0; i < 9 * high / 80; ++i) {
        float x = dice(0.0f, float(kW)), y = dice(2.0f, float(high) - 2.0f), a = dice(0.0f, kTurn);
        const float turn = dice(-0.03f, 0.03f), strong = dice(0.35f, 0.75f);
        const int steps = int(dice(60.0f, 190.0f)) * k / 2;
        for (int s = 0; s < steps; ++s) {
            a += dice(-0.35f, 0.35f) + turn / float(k);
            x += std::cos(a) * 0.4f / float(k) * 2.0f;
            y += std::sin(a) * 0.4f / float(k) * 2.0f;
            const int cx = int(x * float(k)), cy = int(y * float(k));
            if (cx < 0 || cy < 0 || cx + 1 >= w || cy + 1 >= h) continue;
            const float much = strong * std::min(1.0f, float(std::min(s, steps - s)) / 30.0f);
            float& p = crack[size_t(cy) * size_t(w) + size_t(cx)];
            p = std::max(p, much);
            float& q = crack[size_t(cy + 1) * size_t(w) + size_t(cx)]; // its lit edge
            if (q == 0.0f) q = -0.35f * much;
        }
    }
    for (int j = 0; j < h; ++j)
        for (int i = 0; i < w; ++i) {
            const float x = (float(i) + 0.5f) / float(k), y = (float(j) + 0.5f) / float(k);
            const float in_lane = std::fmod(y, 16.0f);
            float grey = 43.0f + 15.0f * (cloud(x / 34.0f, y / 22.0f, 5) - 0.5f) + 13.0f * (cloud(x / 5.0f, y / 4.0f, 9) - 0.5f);
            // The nearest stones.
            const float u = x / kStone, v = y / kStone;
            const int cu = int(std::floor(u)), cv = int(std::floor(v));
            float near = 9.0f, second = 9.0f;
            uint32_t which = 0;
            for (int b = -1; b <= 1; ++b)
                for (int a = -1; a <= 1; ++a) {
                    const float px = float(cu + a) + noise(cu + a, cv + b, 21), py = float(cv + b) + noise(cu + a, cv + b, 22);
                    const float d = (px - u) * (px - u) + (py - v) * (py - v);
                    if (d < near) {
                        second = near;
                        near = d;
                        which = hash(cu + a, cv + b, 23);
                    } else {
                        second = std::min(second, d);
                    }
                }
            const float edge = std::clamp((std::sqrt(second) - std::sqrt(near)) * 2.2f, 0.0f, 1.0f), stone = float(which >> 8) / float(1 << 24);
            grey += (stone * stone * 34.0f - 9.0f) * edge - 9.0f * (1.0f - edge) + 5.0f * (noise(i, j, 31) - 0.5f);
            // Wheels have polished two tracks in each lane, and oil has dripped between them.
            const float t1 = in_lane - 4.2f, t2 = in_lane - 11.8f, middle = in_lane - 8.0f;
            if (lanes) grey -= 6.5f * (std::exp(-t1 * t1 / 3.0f) + std::exp(-t2 * t2 / 3.0f)) * (0.6f + 0.8f * cloud(x / 26.0f, y / 6.0f, 41));
            const float oil = cloud(x / 9.0f, std::floor(y / 16.0f) * 7.0f + in_lane / 6.0f, 51);
            grey -= 60.0f * std::max(0.0f, oil - 0.62f) * std::exp(-middle * middle / 7.0f);
            Rgb c{grey * 1.02f, grey, grey * 0.985f};
            // The paint, worn: dashes between the lanes, a line along each bank.
            const float to_line = std::min(in_lane, 16.0f - in_lane);
            const bool side = y < 8.0f || y > 72.0f, dash = std::fmod(x + 6.0f, 28.0f) < 12.0f;
            const float from_side = std::min(std::abs(y - 1.6f), std::abs(y - 78.4f));
            const float line = side ? from_side : dash ? to_line : 9.0f;
            if (lanes && line < 0.62f) {
                const float worn = cloud(x / 2.3f, y / 1.7f, 61) * 0.7f + stone * 0.3f;
                const float left = std::clamp((worn - 0.3f) * 4.0f, 0.0f, 1.0f) * std::clamp((0.62f - line) * float(k) + 0.3f, 0.0f, 1.0f);
                c = mix(c, {168.0f + 0.4f * grey, 165.0f + 0.4f * grey, 150.0f + 0.4f * grey}, 0.62f * left);
            }
            const float gap = crack[size_t(j) * size_t(w) + size_t(i)];
            c = gap > 0.0f ? mix(c, {8.0f, 8.0f, 9.0f}, gap) : mix(c, {110.0f, 108.0f, 104.0f}, -gap);
            // The banks throw a little shade.
            const float shade = 1.0f - 0.45f * std::exp(-y / 1.6f);
            road[size_t(j) * size_t(w) + size_t(i)] = clip(c.r * shade) << 16 | clip(c.g * shade) << 8 | clip(c.b * shade);
        }
}

void FroggerScene::make(int k) {
    k_ = k;
    make_waves(waves_[0], k, 11.0f, 34.0f, 26, 0.16f, 3);
    make_waves(waves_[1], k, 4.5f, 11.0f, 34, 0.16f, 5);
    make_waves(waves_[2], k, 1.8f, 4.5f, 40, 0.12f, 7);
    waves_[0].vx = 0.16, waves_[0].vy = 0.05;
    waves_[1].vx = 0.09, waves_[1].vy = -0.07;
    waves_[2].vx = 0.20, waves_[2].vy = 0.06;
    make_light();
    make_road(k, kRoadEnd - kRoadTop, true, road_);
    make_road(k, kH - Frogger::kRiver, false, page_);
    garden_.make(k);
}

void FroggerScene::paint(double t, int k, std::vector<uint32_t>& out, bool board) {
    prepare(k);
    const int w = kW * k, n = kTile * k;
    out.assign(size_t(w) * size_t(kH * k), 0);
    std::fill_n(out.begin(), size_t(w) * size_t(kRiverTop * k), Frogger::kWater);
    const std::vector<uint32_t>& road = board ? road_ : page_;
    std::copy(road.begin(), road.end(), out.begin() + ptrdiff_t(w) * (board ? kRoadTop : Frogger::kRiver) * k);
    slope_x_.resize(size_t(w));
    slope_y_.resize(size_t(w));
    struct Layer {
        int x, y;           // whole fine pixels
        int a, b, c, d;     // the share of the four around, out of 64
    };
    std::array<Layer, 3> layers;
    for (size_t i = 0; i < layers.size(); ++i) {
        const auto along = [&](double v) {
            const double at = std::fmod(-v * t * k, double(n));
            return at < 0.0 ? at + n : at;
        };
        const double x = along(waves_[i].vx), y = along(waves_[i].vy);
        const int fx = int((x - std::floor(x)) * 8.0), fy = int((y - std::floor(y)) * 8.0);
        layers[i] = {int(x) % n, int(y) % n, (8 - fx) * (8 - fy), fx * (8 - fy), (8 - fx) * fy, fx * fy};
    }
    for (int y = kRiverTop * k; y < Frogger::kRiver * k; ++y) {
        std::fill(slope_x_.begin(), slope_x_.end(), int16_t(0));
        std::fill(slope_y_.begin(), slope_y_.end(), int16_t(0));
        for (size_t i = 0; i < layers.size(); ++i) {
            const Layer& l = layers[i];
            const size_t row = size_t((y + l.y) % n) * size_t(n), next = size_t((y + l.y + 1) % n) * size_t(n);
            const auto add = [&](const std::vector<int16_t>& from, int16_t* to) {
                const int16_t *r = &from[row], *s = &from[next];
                for (int x = 0; x < w;) {
                    const int u = (x + l.x) % n;
                    if (u == n - 1) { // the tile's edge
                        to[x] = int16_t(to[x] + ((r[u] * l.a + r[0] * l.b + s[u] * l.c + s[0] * l.d) >> 6));
                        ++x;
                        continue;
                    }
                    const int run = std::min(w - x, n - 1 - u);
                    const int16_t *p = r + u, *q = s + u;
                    int16_t* o = to + x;
                    for (int j = 0; j < run; ++j) o[j] = int16_t(o[j] + ((p[j] * l.a + p[j + 1] * l.b + q[j] * l.c + q[j + 1] * l.d) >> 6));
                    x += run;
                }
            };
            add(waves_[i].x, slope_x_.data());
            add(waves_[i].y, slope_y_.data());
        }
        uint32_t* to = &out[size_t(y) * size_t(w)];
        for (int x = 0; x < w; ++x) {
            const int a = std::clamp((slope_x_[size_t(x)] >> kSlopeShift) + kLight / 2, 0, kLight - 1);
            const int b = std::clamp((slope_y_[size_t(x)] >> kSlopeShift) + kLight / 2, 0, kLight - 1);
            to[x] = light_[size_t(b) * kLight + size_t(a)];
        }
    }
    if (board) garden_.paint(t, k, out);
}

} // namespace ae
