#include "core/scramble_sky.h"

#include "core/blast_paint.h"
#include "core/spill.h"
#include "core/starfield.h"

#include <algorithm>
#include <cmath>

namespace ae {

using namespace blast_paint;

namespace {

constexpr int kW = Scramble::kScreenWidth, kH = Scramble::kScreenHeight, kTile = ScrambleSky::kTile;
constexpr float kTurn = 6.2831853f;
constexpr double kShootingEvery = 540.0; // frames
constexpr float kShootingFrames = 34.0f;

uint32_t hash(uint32_t a, uint32_t b) {
    uint32_t h = a * 0x9E3779B1u ^ (b + 0x7F4A7C15u) * 0x85EBCA6Bu;
    h = (h ^ h >> 15) * 0x2C1B3C6Du;
    h = (h ^ h >> 12) * 0x297A2D39u;
    return h ^ h >> 15;
}
float unit(uint32_t a, uint32_t b) { return float(hash(a, b) >> 8) / float(1 << 24); }

float smoothed(float u) { return u * u * (3.0f - 2.0f * u); }
float step(float from, float to, float v) { return smoothed(std::clamp((v - from) / (to - from), 0.0f, 1.0f)); }

// Smooth noise, 0 to 1, that begins again every `round` cells sideways.
float noise(float x, float y, int round, uint32_t seed) {
    const float fx = std::floor(x), fy = std::floor(y);
    const int ix = int(fx), iy = int(fy);
    const auto corner = [&](int i, int j) { return unit(uint32_t(((ix + i) % round + round) % round) + seed * 977u, uint32_t(iy + j + 4096)); };
    const float u = smoothed(x - fx), v = smoothed(y - fy);
    const float top = corner(0, 0) + (corner(1, 0) - corner(0, 0)) * u, low = corner(0, 1) + (corner(1, 1) - corner(0, 1)) * u;
    return top + (low - top) * v;
}
// Several, finer and finer: `cells` across the tile for the first.
float clouds(float x, float y, int cells, int octaves, uint32_t seed) {
    float sum = 0.0f, all = 0.0f, much = 1.0f;
    for (int k = 0; k < octaves; ++k, cells *= 2, much *= 0.55f) {
        const float cell = float(kTile) / float(cells);
        sum += much * noise(x / cell, y / cell, cells, seed + uint32_t(k));
        all += much;
    }
    return sum / all;
}

// Where the Milky Way's middle is: it climbs and comes down again.
float band(float x) { return 104.0f + 44.0f * std::sin(kTurn * x / float(kTile)) + 10.0f * std::sin(2.0f * kTurn * x / float(kTile) + 1.0f); }

Rgb night_at(float x, float y) {
    const float bend = 26.0f * (clouds(x, y, 6, 3, 50) - 0.5f);
    const float off = (y + bend - band(x)) / 46.0f, near = std::exp(-off * off);
    const float cloud = clouds(x, y, 9, 5, 10), dust = step(0.46f, 0.66f, clouds(x, y + 0.6f * bend, 11, 5, 30)) * std::exp(-off * off * 2.6f);
    const float glow = near * (0.3f + 1.1f * step(0.3f, 0.75f, cloud)) * (1.0f - 0.8f * dust);
    const float core = std::exp(-off * off * 3.5f) * step(0.4f, 0.8f, clouds(x, y, 4, 2, 70));
    // Here and there gas that shines, red or blue.
    const float gas = step(0.56f, 0.8f, clouds(x, y, 7, 4, 90)) * (0.25f + 0.75f * near), blue = step(0.35f, 0.65f, clouds(x, y, 3, 2, 110));
    const Rgb shine = mix({46.0f, 9.0f, 30.0f}, {8.0f, 24.0f, 52.0f}, blue);
    return {2.0f + 27.0f * glow + 16.0f * core + shine.r * gas, 3.0f + 27.0f * glow + 10.0f * core + shine.g * gas, 9.0f + 41.0f * glow + 7.0f * core + shine.b * gas};
}

// The last light, low behind the ground, and thin clouds in it.
Rgb evening_at(float x, float y) {
    constexpr std::array<std::pair<float, Rgb>, 6> kLights = {{{0.0f, {5.0f, 7.0f, 34.0f}},
                                                              {70.0f, {8.0f, 15.0f, 62.0f}},
                                                              {130.0f, {22.0f, 25.0f, 86.0f}},
                                                              {180.0f, {58.0f, 34.0f, 92.0f}},
                                                              {215.0f, {104.0f, 46.0f, 76.0f}},
                                                              {256.0f, {128.0f, 62.0f, 56.0f}}}};
    Rgb own = kLights.back().second;
    for (size_t i = 0; i + 1 < kLights.size(); ++i)
        if (y < kLights[i + 1].first) {
            own = mix(kLights[i].second, kLights[i + 1].second, std::max(0.0f, y - kLights[i].first) / (kLights[i + 1].first - kLights[i].first));
            break;
        }
    // Long and flat: the noise is squeezed upright.
    const float cloud = step(0.5f, 0.78f, clouds(x, y * 4.5f, 5, 5, 130)) * step(80.0f, 170.0f, y);
    own = mix(own, {own.r * 0.62f + 8.0f, own.g * 0.55f, own.b * 0.72f}, cloud);
    const float edge = step(0.44f, 0.5f, clouds(x, y * 4.5f + 7.0f, 5, 5, 130)) * (1.0f - cloud) * step(110.0f, 200.0f, y);
    return {own.r + 20.0f * edge, own.g + 9.0f * edge, own.b + 4.0f * edge};
}

// Where two skies meet, or one and the dark: u 0 to 256.
void blend(uint32_t* to, const uint32_t* a, const uint32_t* b, int n, uint32_t u) {
    for (int x = 0; x < n; ++x) {
        const uint32_t p = a[x], q = b ? b[x] : 0u;
        const uint32_t rb = ((p & 0xFF00FFu) * (256 - u) + (q & 0xFF00FFu) * u) >> 8 & 0xFF00FFu;
        const uint32_t g = ((p & 0x00FF00u) * (256 - u) + (q & 0x00FF00u) * u) >> 8 & 0x00FF00u;
        to[x] = rb | g;
    }
}

} // namespace

ScrambleSky::ScrambleSky() {
    constexpr std::array<int, 3> kCount = {620, 190, 56};
    uint32_t n = 0;
    for (int plane = 0; plane < kPlanes; ++plane)
        for (int i = 0; i < kCount[size_t(plane)]; ++i, ++n) {
            Star s{};
            s.plane = uint8_t(plane);
            s.x = unit(n, 1) * float(kTile);
            s.y = unit(n, 2) * float(kH);
            // The far ones gather along the Milky Way.
            if (plane == 0 && i % 5 < 3) s.y = std::clamp(band(s.x) + 34.0f * (unit(n, 3) + unit(n, 4) + unit(n, 5) - 1.5f), 0.0f, float(kH) - 1.0f);
            const float roll = unit(n, 6);
            const int hue = roll < 0.24f ? 0 : roll < 0.62f ? 1 : roll < 0.86f ? 2 : 3;
            const uint32_t c = ParallaxStars::colour(hue, 63);
            s.colour = {float(c >> 16 & 255), float(c >> 8 & 255), float(c & 255)};
            const float much = unit(n, 7), rare = much * much * much;
            s.power = plane == 0 ? 0.26f + 0.40f * rare : plane == 1 ? 0.38f + 0.45f * rare : 0.62f + 0.38f * rare;
            s.size = plane == 0 ? 0.32f : plane == 1 ? 0.42f + 0.18f * rare : 0.55f + 0.35f * rare;
            s.rays = plane == 2 && i % 7 == 0;
            if (s.rays) s.size = 0.95f, s.power = 1.0f;
            s.pace = 0.025f + 0.09f * unit(n, 8);
            s.phase = kTurn * unit(n, 9);
            s.depth = 0.12f + 0.33f * unit(n, 10);
            stars_.push_back(s);
        }
}

void ScrambleSky::update(const Scramble& s) {
    const uint64_t f = s.frame_count();
    const float dusk = s.sky() ? 1.0f : 0.0f, light = s.stars() || s.sky() ? 1.0f : 0.0f;
    if (valid_ && f == frame_ + 1) {
        dusk_ += std::clamp(dusk - dusk_, -kFade, kFade);
        light_ += std::clamp(light - light_, -kFade, kFade);
    } else if (!valid_ || f != frame_) { // a state, a rewind
        dusk_ = dusk;
        light_ = light;
    }
    valid_ = true;
    frame_ = f;
}

// Computed at the game's own size, then enlarged with a grain finer than a
// step of colour, so that no edge shows in so dark a picture.
void ScrambleSky::make(int k) {
    k_ = k;
    const int wide = kTile * k, high = kH * k;
    std::vector<Rgb> small(size_t(kTile) * size_t(kH + 1));
    for (int which = 0; which < 2; ++which) {
        for (int y = 0; y <= kH; ++y)
            for (int x = 0; x < kTile; ++x) small[size_t(y) * kTile + size_t(x)] = which ? evening_at(float(x), float(y)) : night_at(float(x), float(y));
        std::vector<uint32_t>& big = which ? evening_ : night_;
        big.resize(size_t(wide) * size_t(high));
        for (int y = 0; y < high; ++y) {
            const Rgb* line = &small[size_t(y / k) * kTile];
            const float v = float(y % k) / float(k);
            for (int x = 0; x < wide; ++x) {
                const int a = x / k, b = (a + 1) % kTile;
                const float u = float(x % k) / float(k), grain = unit(uint32_t(x), uint32_t(y));
                const Rgb own = mix(mix(line[a], line[b], u), mix(line[kTile + a], line[kTile + b], u), v);
                big[size_t(y) * size_t(wide) + size_t(x)] = clip(own.r + grain) << 16 | clip(own.g + grain) << 8 | clip(own.b + grain);
            }
        }
    }
}

void ScrambleSky::stars(double t, double ground, int k, std::vector<uint32_t>& out) const {
    SpillCanvas c{out, kW * k, kH * k};
    const float s = float(k), time = float(std::fmod(t, 100000.0)), shown = light_ * (1.0f - 0.35f * dusk_);
    std::array<double, 3> gone{};
    for (size_t p = 0; p < gone.size(); ++p) gone[p] = std::fmod(ground * kSpeed[p], double(kTile));
    for (const Star& star : stars_) {
        double x = double(star.x) - gone[star.plane];
        x -= std::floor(x / kTile) * kTile;
        if (x > kTile - 8) x -= kTile;
        if (x > kW + 8) continue;
        // The last light puts out the low ones.
        const float low = 1.0f - dusk_ * step(90.0f, 210.0f, star.y);
        const float twinkle = 1.0f - star.depth * (0.5f + 0.5f * std::sin(star.pace * time + star.phase) * std::sin(0.37f * star.pace * time + 2.0f * star.phase));
        const float power = star.power * shown * low * twinkle;
        if (power < 0.02f) continue;
        const float px = float(x) * s, py = star.y * s, r = std::max(0.9f, star.size * s);
        const auto& own = star.colour;
        // Spread over the dots it lies on: it glides, never jumps.
        c.light(px, py, r * 1.7f, own[0], own[1], own[2], 1.25f * power);
        if (star.plane == 0) continue;
        c.light(px, py, r * 4.5f, own[0], own[1], own[2], (star.rays ? 0.26f : 0.10f) * power);
        if (!star.rays) continue;
        c.light(px, py, r * 1.1f, 255.0f, 255.0f, 255.0f, power);
        const float far = (3.2f + 1.6f * twinkle) * s;
        for (int i = 1; i <= 7; ++i) { // four thin rays
            const float at = far * float(i) / 7.0f, much = 0.5f * power * (1.0f - float(i) / 8.0f);
            for (int side = 0; side < 4; ++side)
                c.light(px + (side < 2 ? (side ? at : -at) : 0.0f), py + (side < 2 ? 0.0f : side == 2 ? at : -at), std::max(1.0f, 0.32f * s), own[0], own[1], own[2], much);
        }
    }
}

void ScrambleSky::shooting(double t, int k, std::vector<uint32_t>& out) const {
    const double turn = std::floor(t / kShootingEvery);
    const uint32_t n = uint32_t(int64_t(turn));
    const float age = float(t - turn * kShootingEvery) - unit(n, 201) * float(kShootingEvery - kShootingFrames);
    if (age < 0.0f || age > kShootingFrames) return;
    SpillCanvas c{out, kW * k, kH * k};
    const float u = age / kShootingFrames, much = std::sin(0.5f * kTurn * u) * light_ * (1.0f - 0.5f * dusk_), s = float(k);
    const float a = kTurn * (0.05f + 0.09f * unit(n, 202)), way = unit(n, 203) < 0.7f ? -1.0f : 1.0f; // mostly the way the stars go
    const float x = (way < 0.0f ? 90.0f : 20.0f) + 114.0f * unit(n, 204) + way * std::cos(a) * 3.0f * age, y = 44.0f + 66.0f * unit(n, 205) + std::sin(a) * 3.0f * age;
    for (int i = 0; i < 40; ++i) { // the tail, thinner and thinner
        const float back = 0.75f * float(i), left = 1.0f - float(i) / 40.0f;
        if (back > 3.0f * age) break;
        c.light((x - way * std::cos(a) * back) * s, (y - std::sin(a) * back) * s, std::max(1.0f, (0.35f + 0.4f * left) * s), 200.0f, 220.0f, 255.0f, 0.5f * much * left * left);
    }
    c.light(x * s, y * s, 3.4f * s, 190.0f, 215.0f, 255.0f, 0.35f * much);
}

void ScrambleSky::paint(double t, double ground, int k, std::vector<uint32_t>& out) {
    if (k_ != k) make(k);
    const int w = kW * k, h = kH * k, wide = kTile * k;
    out.resize(size_t(w) * size_t(h));
    if (light_ <= 0.0f) {
        std::fill(out.begin(), out.end(), 0u);
        return;
    }
    const double gone = std::fmod(ground * kFarSpeed, double(kTile));
    const int from = int((gone < 0.0 ? gone + kTile : gone) * k) % wide, first = std::min(w, wide - from);
    const uint32_t u = uint32_t(std::lround(256.0f * smoothed(dusk_))), dark = uint32_t(std::lround(256.0f * (1.0f - smoothed(light_))));
    for (int y = 0; y < h; ++y) {
        uint32_t* to = &out[size_t(y) * size_t(w)];
        for (int part = 0; part < 2; ++part) {
            const size_t at = size_t(y) * size_t(wide) + size_t(part ? 0 : from);
            const int n = part ? w - first : first;
            uint32_t* here = to + (part ? first : 0);
            if (!n) continue;
            if (u == 0 || u == 256) std::copy_n((u ? evening_ : night_).data() + at, n, here);
            else blend(here, night_.data() + at, evening_.data() + at, n, u);
        }
        if (dark) blend(to, to, nullptr, w, dark);
    }
    stars(t, ground, k, out);
    shooting(t, k, out);
}

} // namespace ae
