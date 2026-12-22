#include "core/dkong_fx.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace ae {

namespace {

constexpr float kTurn = 6.2831853f;
constexpr uint32_t kClear = 0x01000000u; // the board's colours never use the top byte
constexpr int kW = DonkeyKong::kScreenWidth, kH = DonkeyKong::kScreenHeight;

struct Rgb {
    float r, g, b;
};
Rgb rgb(uint32_t c) { return {float(c >> 16 & 255), float(c >> 8 & 255), float(c & 255)}; }
Rgb mix(Rgb a, Rgb b, float u) { return {a.r + (b.r - a.r) * u, a.g + (b.g - a.g) * u, a.b + (b.b - a.b) * u}; }
uint32_t clip(float v) { return uint32_t(std::clamp(v, 0.0f, 255.0f)); }

struct Canvas {
    std::vector<uint32_t>& out;
    int w, h;
    // Adds light.
    void light(int x, int y, Rgb c, float s) {
        uint32_t& p = out[size_t(y) * size_t(w) + size_t(x)];
        const Rgb q = rgb(p);
        p = clip(q.r + c.r * s) << 16 | clip(q.g + c.g * s) << 8 | clip(q.b + c.b * s);
    }
    // Covers: s 1 hides what is under.
    void cover(int x, int y, Rgb c, float s) {
        uint32_t& p = out[size_t(y) * size_t(w) + size_t(x)];
        const Rgb q = mix(rgb(p), c, std::clamp(s, 0.0f, 1.0f));
        p = clip(q.r) << 16 | clip(q.g) << 8 | clip(q.b);
    }
    // Calls f(x, y, dx, dy) for each fine pixel of the square around a point.
    template <class F> void around(float cx, float cy, float r, F&& f) {
        const int x0 = std::max(0, int(std::floor(cx - r))), x1 = std::min(w - 1, int(std::ceil(cx + r)));
        const int y0 = std::max(0, int(std::floor(cy - r))), y1 = std::min(h - 1, int(std::ceil(cy + r)));
        for (int y = y0; y <= y1; ++y)
            for (int x = x0; x <= x1; ++x) f(x, y, float(x) + 0.5f - cx, float(y) + 0.5f - cy);
    }
    void glow(float cx, float cy, float r, Rgb c, float s) {
        if (r <= 0.0f || s <= 0.0f) return;
        around(cx, cy, r, [&](int x, int y, float dx, float dy) {
            const float q = 1.0f - (dx * dx + dy * dy) / (r * r);
            if (q > 0.0f) light(x, y, c, q * q * s);
        });
    }
};

// How far something thrown at speed 1 has gone after `age` frames, the air slowing it down.
float thrown(float age, float drag) { return (1.0f - std::exp(-drag * age)) / drag; }

bool is_barrel(int code) { return code >= 0x15 && code <= 0x1B; }
bool is_fire(int code) { return code == 0x3D || code == 0x3E || code == 0x4D || code == 0x4E; }

constexpr float kPlankFall = 0.075f, kPlankDrag = 0.03f, kSparkDrag = 0.07f;

} // namespace

void DonkeyKongFx::reset() {
    sparks_.clear();
    planks_.clear();
    blasts_.clear();
    dust_.clear();
    valid_ = false;
}

float DonkeyKongFx::random(float from, float to) {
    seed_ = seed_ * 1664525u + 1013904223u;
    return from + (to - from) * float(seed_ >> 8) / float(1 << 24);
}

void DonkeyKongFx::burst(const DonkeyKong& dk, const uint8_t* sprite, double born) {
    const int code = sprite[1] & 0x7F;
    const bool barrel = is_barrel(code), fire = is_fire(code);
    ++(barrel ? barrels_ : others_);
    const float left = float(DonkeyKong::sprite_x(sprite)), top = float(DonkeyKong::sprite_y(sprite));
    const float cx = left + 8.0f, cy = top + 8.0f;
    std::array<uint32_t, 256> picture;
    dk.sprite_upright(sprite, picture.data(), kClear);
    std::vector<uint32_t> colours;
    for (int y = 0; y < 16; ++y)
        for (int x = 0; x < 16; ++x) {
            const uint32_t c = picture[size_t(y * 16 + x)];
            if (c == kClear) continue;
            colours.push_back(c);
            // Each dot thrown outwards, the edge the fastest.
            const float dx = float(x) - 7.5f, dy = float(y) - 7.5f, d = std::max(1.0f, std::hypot(dx, dy));
            const float speed = random(0.5f, 1.5f) * (0.6f + d / 8.0f), wide = random(-0.35f, 0.35f);
            sparks_.push_back({left + float(x) + 0.5f, top + float(y) + 0.5f, dx / d * speed + wide,
                               dy / d * speed + random(-0.5f, 0.1f), fire ? -0.012f : 0.05f, c, born,
                               random(18.0f, 40.0f), random(0.8f, 1.3f)});
        }
    if (colours.empty()) return;
    const uint32_t glow = fire ? 0xFF7820u : barrel && code >= 0x18 ? 0x60C8FFu : 0xFFB450u;
    blasts_.push_back({cx, cy, fire ? 1.15f : 1.0f, glow, born});
    for (int i = 0; i < (fire ? 70 : 26); ++i) { // embers
        const float a = random(0.0f, kTurn), speed = random(0.3f, fire ? 2.4f : 1.9f);
        sparks_.push_back({cx, cy, std::cos(a) * speed, std::sin(a) * speed - 0.3f, fire ? -0.02f : 0.03f,
                           i % 3 ? glow : 0xFFF0B0u, born, random(22.0f, fire ? 62.0f : 44.0f), random(0.6f, 1.1f)});
    }
    if (!barrel) return;
    for (int i = 0; i < 12; ++i) { // planks, all around, more of them upwards
        const float a = (float(i) + random(-0.3f, 0.3f)) * kTurn / 12.0f, speed = random(0.7f, 1.6f);
        planks_.push_back({cx + std::cos(a) * 3.0f, cy + std::sin(a) * 3.0f, std::cos(a) * speed,
                           std::sin(a) * speed - 0.9f, a, random(-0.35f, 0.35f), random(4.0f, 7.0f), random(1.4f, 2.2f),
                           colours[size_t(random(0.0f, float(colours.size()) - 0.01f))], born});
    }
}

void DonkeyKongFx::crash(double born, float x, float y) {
    ++crashes_;
    blasts_.push_back({x, y, 1.3f, 0xFFD9A0u, born});
    for (int i = 0; i < 26; ++i) {
        const float side = i % 2 ? 1.0f : -1.0f;
        dust_.push_back({x + side * random(2.0f, 16.0f), y - random(0.0f, 3.0f), side * random(0.4f, 2.4f),
                         random(-0.55f, -0.05f), random(4.0f, 9.0f), random(40.0f, 80.0f), born});
    }
    for (int i = 0; i < 46; ++i) {
        const float a = random(-kTurn / 2.0f, 0.0f), speed = random(0.8f, 2.8f);
        sparks_.push_back({x + random(-12.0f, 12.0f), y, std::cos(a) * speed, std::sin(a) * speed, 0.07f,
                           i % 3 ? 0xFFC060u : 0xC8D8FFu, born, random(24.0f, 56.0f), random(0.7f, 1.2f)});
    }
}

void DonkeyKongFx::update(const DonkeyKong& dk) {
    const uint64_t f = dk.frame_count();
    if (valid_ && f != frame_ + 1) reset(); // a state, a rewind
    const DonkeyKong::SpriteList now = dk.sprite_list();
    const double born = double(f) - 1.0;
    if (valid_) {
        const uint8_t* ring = &now[size_t(DonkeyKong::kImpactSlot) * 4];
        const uint8_t* before = &list_[size_t(DonkeyKong::kImpactSlot) * 4];
        if (DonkeyKong::impact(ring) && !DonkeyKong::impact(before)) {
            // The ring takes the place of the thing smashed, there a frame ago.
            const uint8_t* hit = nullptr;
            int nearest = 9;
            for (int i = 32; i < 63; ++i) {
                const uint8_t* s = &list_[size_t(i) * 4];
                const int d = std::abs(s[0] - ring[0]) + std::abs(s[3] - ring[3]);
                if (s[0] && d < nearest) {
                    nearest = d;
                    hit = s;
                }
            }
            if (hit) burst(dk, hit, born);
        }
        if (dk.events().kong_falls) {
            // Under the middle of his sprites.
            float left = 1e9f, right = -1e9f, low = 0.0f;
            for (int i = 2; i < 12; ++i) {
                const uint8_t* s = &now[size_t(i) * 4];
                if (!s[0] || (s[1] & 0x7F) == 0x70) continue; // (an empty picture)
                left = std::min(left, float(DonkeyKong::sprite_x(s)));
                right = std::max(right, float(DonkeyKong::sprite_x(s)) + 16.0f);
                low = std::max(low, float(DonkeyKong::sprite_y(s)) + 16.0f);
            }
            if (right > left) crash(born, (left + right) / 2.0f, low);
        }
    }
    auto gone = [&](const auto& e, double life) { return double(f) - e.born > life; };
    std::erase_if(sparks_, [&](const Spark& e) { return gone(e, e.life); });
    std::erase_if(planks_, [&](const Plank& e) { return gone(e, kPlankFrames); });
    std::erase_if(blasts_, [&](const Blast& e) { return gone(e, kRingFrames); });
    std::erase_if(dust_, [&](const Dust& e) { return gone(e, e.life); });
    list_ = now;
    frame_ = f;
    valid_ = true;
}

void DonkeyKongFx::draw(double t, int k, std::vector<uint32_t>& out) const {
    Canvas c{out, kW * k, kH * k};
    if (out.size() != size_t(c.w) * size_t(c.h)) return;
    const float z = float(k);
    for (const Dust& d : dust_) {
        const float age = float(t - d.born);
        if (age < 0.0f || age >= d.life) continue;
        const float u = age / d.life, far = thrown(age, 0.05f);
        const float r = d.size * (0.6f + 1.3f * std::sqrt(u)) * z;
        const float strength = 0.42f * (1.0f - u) * std::min(1.0f, age / 3.0f);
        c.around((d.x + d.vx * far) * z, (d.y + d.vy * far) * z, r, [&](int x, int y, float dx, float dy) {
            const float q = 1.0f - (dx * dx + dy * dy) / (r * r);
            if (q > 0.0f) c.cover(x, y, {190.0f, 170.0f, 150.0f}, q * strength);
        });
    }
    for (const Plank& p : planks_) {
        const float age = float(t - p.born);
        if (age < 0.0f || age >= float(kPlankFrames)) continue;
        const float far = thrown(age, kPlankDrag);
        const float cx = (p.x + p.vx * far) * z, cy = (p.y + p.vy * far + kPlankFall * age * age / 2.0f) * z;
        const float a = p.angle + p.turn * thrown(age, 0.015f), ca = std::cos(a), sa = std::sin(a);
        const float hl = p.length * z / 2.0f, hw = p.width * z / 2.0f;
        const float fade = std::clamp((float(kPlankFrames) - age) / 16.0f, 0.0f, 1.0f);
        const Rgb wood = rgb(p.colour);
        c.around(cx, cy, hl + hw, [&](int x, int y, float dx, float dy) {
            const float along = dx * ca + dy * sa, across = dy * ca - dx * sa;
            if (std::abs(along) > hl || std::abs(across) > hw) return;
            // A lit side and a dark one: it reads as a piece of wood turning.
            const float shade = across < -hw * 0.3f ? 1.0f : 0.68f;
            c.cover(x, y, {wood.r * shade, wood.g * shade, wood.b * shade}, fade);
        });
    }
    for (const Spark& s : sparks_) {
        const float age = float(t - s.born);
        if (age < 0.0f || age >= s.life) continue;
        const float u = age / s.life, far = thrown(age, kSparkDrag);
        const Rgb own = rgb(s.colour), hot{255.0f, 250.0f, 230.0f};
        const Rgb now = mix(hot, own, std::min(1.0f, u * 4.0f)); // white-hot, then its colour
        c.glow((s.x + s.vx * far) * z, (s.y + s.vy * far + s.fall * age * age / 2.0f) * z,
               s.size * z * (1.25f - 0.5f * u), now, 1.3f * (1.0f - u * u));
    }
    for (const Blast& b : blasts_) {
        const float age = float(t - b.born);
        if (age < 0.0f) continue;
        const float x = b.x * z, y = b.y * z;
        const Rgb tint = rgb(b.colour);
        if (age < float(kFlashFrames)) {
            const float u = age / float(kFlashFrames), fade = (1.0f - u) * (1.0f - u);
            c.glow(x, y, (30.0f + 14.0f * u) * b.scale * z, tint, 0.7f * fade);
            c.glow(x, y, (13.0f - 5.0f * u) * b.scale * z, {255.0f, 250.0f, 235.0f}, 1.5f * fade);
        }
        if (age < float(kRingFrames)) {
            const float u = age / float(kRingFrames);
            const float r = (5.0f + 27.0f * (1.0f - (1.0f - u) * (1.0f - u))) * b.scale * z, half = (2.6f - 1.6f * u) * z;
            const float s = 0.9f * (1.0f - u);
            c.around(x, y, r + half, [&](int px, int py, float dx, float dy) {
                const float q = 1.0f - std::abs(std::hypot(dx, dy) - r) / half;
                if (q > 0.0f) c.light(px, py, tint, q * s);
            });
        }
    }
}

} // namespace ae
