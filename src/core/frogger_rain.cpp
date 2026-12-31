#include "core/frogger_rain.h"

#include "core/blast_paint.h"
#include "core/frogger_night.h"
#include "core/frogger_scene.h"

#include <algorithm>
#include <cmath>

namespace ae {

using namespace blast_paint;

namespace {

constexpr int kW = Frogger::kScreenWidth, kH = Frogger::kScreenHeight;
constexpr int kRoadTop = FroggerScene::kRoadTop, kRoadEnd = FroggerScene::kRoadEnd;
constexpr float kSlant = 0.6f; // a circle on the ground, as for FroggerSplash
constexpr float kFall = 10.5f, kLean = 0.13f; // of a drop: pixels a frame, and to the left as it falls

uint32_t hash(uint32_t a, uint32_t b, uint32_t c = 0) {
    uint32_t h = a * 374761393u + b * 668265263u + c * 2246822519u + 97u;
    h = (h ^ (h >> 15)) * 2654435761u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}
float dice(uint32_t a, uint32_t b, uint32_t c) { return float(hash(a, b, c) >> 8) / float(1 << 24); }

float smooth_noise(float x, float y, uint32_t seed) {
    const int i = int(std::floor(x)), j = int(std::floor(y));
    float u = x - float(i), v = y - float(j);
    u = u * u * (3.0f - 2.0f * u);
    v = v * v * (3.0f - 2.0f * v);
    const auto at = [&](int a, int b) { return dice(uint32_t(a + 50), uint32_t(b + 50), seed); };
    const float a = at(i, j), b = at(i + 1, j), c = at(i, j + 1), d = at(i + 1, j + 1);
    return a + (b - a) * u + (c - a + (a - b - c + d) * u) * v;
}

float eased(double v) {
    const float u = float(std::clamp(v, 0.0, 1.0));
    return u * u * (3.0f - 2.0f * u);
}

// The mark on a dot stays.
void tint(uint32_t& p, Rgb own, float s) {
    const Rgb q = mix(rgb(p), own, std::clamp(s, 0.0f, 1.0f));
    p = (p & 0xFF000000u) | clip(q.r) << 16 | clip(q.g) << 8 | clip(q.b);
}

} // namespace

bool FroggerRain::falls(uint32_t lot) { return dice(lot, 1, 2) < kChance; }

void FroggerRain::update(const Frogger& s) {
    const uint64_t f = s.frame_count();
    const double gone = valid_ ? double(int64_t(f - frame_)) : 0.0; // below 0: rewound
    const bool follows = valid_ && gone == 1.0;
    valid_ = true;
    frame_ = f;
    if (!s.playing()) { // never in the demo
        skies_ = {};
        return;
    }
    player_ = s.current_player();
    Sky& sky = skies_[size_t(player_)];
    sky.clock += gone;
    const int board = s.board_number(player_), homes = s.homes_filled(player_);
    if (board != sky.board) {
        if (sky.came && sky.to > sky.clock) sky.to = sky.clock; // it stops with its board
        if (!sky.came) sky.comes = false;
        sky.board = board;
        sky.since = sky.clock;
        sky.known = follows;
        sky.drawn = false;
    } else if (sky.drawn && !homes && sky.clock < sky.drawn_at) { // rewound before the first frog
        sky.drawn = sky.comes = sky.came = false;
    } else if (!sky.drawn && follows && sky.known && !sky.homes && homes) {
        sky.drawn = true;
        sky.drawn_at = sky.clock;
        const uint32_t lot = hash(uint32_t(f), uint32_t(s.score(player_)), uint32_t(board));
        sky.comes = falls(lot);
        sky.came = false;
        const float so_far = float(sky.clock - sky.since);
        sky.from = sky.clock + kClouds + 0.5f * dice(lot, 3, 4) * board_time(so_far, homes);
    }
    if (sky.comes && !sky.came && sky.clock >= sky.from) {
        sky.came = true;
        sky.to = sky.from + std::max(kShortest, kShare * board_time(float(sky.clock - sky.since), std::max(1, homes)));
    }
    sky.homes = homes;
}

float FroggerRain::rain() const {
    const Sky& s = skies_[size_t(player_)];
    if (!s.comes || !s.came || s.clock < s.from) return 0.0f;
    return eased((s.clock - s.from) / kRise) * (1.0f - eased((s.clock - s.to) / kRise));
}

float FroggerRain::clouds() const {
    const Sky& s = skies_[size_t(player_)];
    if (!s.comes) return 0.0f;
    const float come = eased((s.clock - s.from + kClouds) / (kRise + kClouds));
    return s.came ? come * (1.0f - eased((s.clock - s.to) / (kRise + kClouds))) : come;
}

float FroggerRain::wet() const {
    const Sky& s = skies_[size_t(player_)];
    if (!s.comes || !s.came || s.clock < s.from) return 0.0f;
    const double end = std::min(s.clock, s.to + kRise * 0.5);
    return eased((end - s.from) / (2.0 * kRise)) * (1.0f - float(std::clamp((s.clock - s.to - kRise * 0.5) / kDrying, 0.0, 1.0)));
}

// Each drop falls, splashes, and comes back elsewhere.
bool FroggerRain::drop(int i, double t, Drop& d) const {
    const uint32_t own = uint32_t(i);
    const double at = t / kPeriod + dice(own, 5, 6);
    const double turn = std::floor(at);
    const uint32_t c = uint32_t(int64_t(turn));
    d.strong = std::clamp((rain() * 1.1f - dice(own, c, 7)) * 10.0f, 0.0f, 1.0f);
    if (d.strong <= 0.0f) return false;
    d.x = dice(own, c, 8) * float(kW);
    d.y = float(FroggerNight::kTop) + dice(own, c, 9) * float(FroggerNight::kEnd - FroggerNight::kTop);
    d.size = 0.6f + 0.4f * dice(own, c, 10);
    d.age = float(at - turn) * kPeriod - kLands;
    return true;
}

void FroggerRain::prepare(int k) const {
    const int w = kW * k, high = (kRoadEnd - kRoadTop) * k;
    if (k_ == k) return;
    k_ = k;
    // The hollows: along the wheels' tracks rather.
    hollows_.resize(size_t(w) * size_t(high));
    for (int y = 0; y < high; ++y)
        for (int x = 0; x < w; ++x) {
            const float gx = (float(x) + 0.5f) / float(k), gy = (float(y) + 0.5f) / float(k);
            const float n = 0.62f * smooth_noise(gx / 24.0f, gy / 9.0f, 61) + 0.28f * smooth_noise(gx / 8.0f, gy / 4.0f, 62) + 0.1f * smooth_noise(gx / 2.5f, gy / 1.6f, 63);
            hollows_[size_t(y) * size_t(w) + size_t(x)] = uint8_t(clip(255.0f * n));
        }
}

void FroggerRain::draw_ground(double t, int k, std::vector<uint32_t>& out) const {
    const int w = kW * k, high = (kRoadEnd - kRoadTop) * k;
    prepare(k);
    if (const float soaked = wet(); soaked > 0.0f) {
        const int level = 255 - int(108.0f * soaked), dim = 256 - int(82.0f * soaked);
        for (int y = 0; y < high; ++y) {
            uint32_t* to = &out[size_t(kRoadTop * k + y) * size_t(w)];
            const uint8_t* hollow = &hollows_[size_t(y) * size_t(w)];
            for (int x = 0; x < w; ++x) {
                const uint32_t p = to[x];
                if (p >> 24) continue;
                // Damp, then under water: the sky in it, a rim where it begins.
                const int deep = std::clamp((hollow[x] - level) * 14, 0, 256), rim = deep > 0 && deep < 110 ? 14 : 0;
                const auto of = [&](int shift, int sky) {
                    const int v = int(p >> shift & 255) * dim >> 8;
                    return uint32_t(std::min(255, ((v * (256 - deep) + (v * 5 / 8 + sky) * deep) >> 8) + rim)) << shift;
                };
                to[x] = of(16, 30) | of(8, 41) | of(0, 52);
            }
        }
    }
    const float s = float(k);
    Drop d;
    if (rain() <= 0.0f) return;
    for (int i = 0; i < kDrops; ++i) {
        if (!drop(i, t, d) || d.age < 0.0f) continue;
        const int cx = int(d.x * s), cy = int(d.y * s);
        const bool river = d.y >= 48.0f && d.y < float(Frogger::kRiver), road = d.y >= float(kRoadTop) && d.y < float(kRoadEnd);
        if (!river && !road) continue;
        const uint32_t on = out[size_t(cy) * size_t(w) + size_t(cx)] >> 24;
        if (on == FroggerNight::kFrog >> 24) continue; // it stays clear
        // A ring that spreads: far on the water, at once gone on the road.
        const float life = on ? 0.0f : river ? kPeriod - kLands : 11.0f;
        if (d.age < life) {
            const float u = d.age / life, r = (river ? 5.2f : 2.6f) * d.size * std::sqrt(u) + 0.3f, thick = river ? 0.55f : 0.45f, much = d.strong * (1.0f - u) * (river ? 0.62f : 0.5f);
            const int top = (river ? 48 : kRoadTop) * k, end = (river ? Frogger::kRiver : kRoadEnd) * k, reach = int((r + thick) * s) + 1, tall = int((r + thick) * s * kSlant) + 1;
            for (int y = std::max(top, cy - tall); y <= std::min(end - 1, cy + tall); ++y)
                for (int x = std::max(0, cx - reach); x <= std::min(w - 1, cx + reach); ++x) {
                    uint32_t& p = out[size_t(y) * size_t(w) + size_t(x)];
                    if (p >> 24) continue; // under what floats
                    const float dx = (float(x) + 0.5f) / s - d.x, dy = ((float(y) + 0.5f) / s - d.y) / kSlant, far = std::sqrt(dx * dx + dy * dy);
                    const float line = 1.0f - std::abs(far - r) / thick, dark = 1.0f - std::abs(far - r + 1.1f) / thick;
                    if (line > 0.0f) tint(p, {196.0f, 222.0f, 236.0f}, line * much);
                    else if (dark > 0.0f && river) tint(p, {4.0f, 24.0f, 44.0f}, dark * much * 0.7f);
                }
        }
        // And droplets that leap up.
        if (constexpr float kLeap = 8.0f; d.age < kLeap)
            for (int j = 0; j < 3; ++j) {
                const float a = 6.2831853f * (float(j) / 3.0f + dice(uint32_t(i), uint32_t(j), 11)), u = d.age / kLeap, far = (0.6f + 1.9f * u) * d.size;
                const float x = (d.x + far * std::cos(a)) * s, y = (d.y + far * std::sin(a) * kSlant - 7.0f * u * (1.0f - u) * d.size) * s, r = 0.34f * s;
                for (int v = int(y - r); v <= int(y + r); ++v)
                    for (int h = int(x - r); h <= int(x + r); ++h)
                        if (h >= 0 && h < w && v >= FroggerNight::kTop * k && v < FroggerNight::kEnd * k) {
                            const float q = r + 0.5f - std::hypot(float(h) + 0.5f - x, float(v) + 0.5f - y);
                            uint32_t& p = out[size_t(v) * size_t(w) + size_t(h)];
                            if (q > 0.0f && p >> 24 != FroggerNight::kFrog >> 24 && p >> 24 != FroggerNight::kText >> 24) tint(p, {225.0f, 238.0f, 246.0f}, std::min(1.0f, q) * 0.75f * d.strong * (1.0f - u * u));
                        }
            }
    }
}

void FroggerRain::draw_drops(double t, int k, float dark, const std::vector<uint8_t>& light, int lit_from, int lit_end, std::vector<uint32_t>& out) const {
    if (rain() <= 0.0f) return;
    const int w = kW * k, top = FroggerNight::kTop * k, end = FroggerNight::kEnd * k;
    const float s = float(k);
    const Rgb air = mix({196.0f, 212.0f, 226.0f}, {112.0f, 132.0f, 166.0f}, dark), lamp{255.0f, 244.0f, 214.0f};
    Drop d;
    for (int i = 0; i < kDrops; ++i) {
        if (!drop(i, t, d) || d.age >= 0.0f) continue;
        const float head = d.y + d.age * kFall, tall = 8.0f + 11.0f * d.size, wide = (0.16f + 0.16f * d.size) * s, much = d.strong * (0.16f + 0.42f * d.size * d.size);
        const int y0 = std::max(top, int((head - tall) * s)), y1 = std::min({end, kH * k, int(head * s)});
        for (int y = y0; y < y1; ++y) {
            const float up = (head * s - float(y)) / (tall * s), x = (d.x + kLean * (d.y - (float(y) + 0.5f) / s)) * s; // thin at its tail
            const float strong = much * (1.0f - up) * std::min(1.0f, up * 12.0f);
            const int first = int(std::floor(x - wide)), last = int(std::floor(x + wide));
            for (int h = std::max(0, first); h <= std::min(w - 1, last); ++h) {
                const float cover = std::min(float(h + 1), x + wide) - std::max(float(h), x - wide);
                if (cover <= 0.0f) continue;
                const float lit = dark > 0.0f && y >= lit_from && y < lit_end ? float(light[size_t(y) * size_t(w) + size_t(h)]) / 255.0f : 0.0f;
                tint(out[size_t(y) * size_t(w) + size_t(h)], mix(air, lamp, lit), strong * cover * (1.0f + 1.5f * lit));
            }
        }
    }
}

} // namespace ae
