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

struct Canvas : SpillCanvas {
    // Adds light.
    void light(int x, int y, Rgb c, float s) {
        uint32_t& p = at(x, y);
        const Rgb q = rgb(p);
        p = (p & 0xFF000000u) | clip(q.r + c.r * s) << 16 | clip(q.g + c.g * s) << 8 | clip(q.b + c.b * s);
    }
    // Covers: s 1 hides what is under.
    void cover(int x, int y, Rgb c, float s) {
        uint32_t& p = at(x, y);
        s = std::clamp(s, 0.0f, 1.0f);
        const Rgb q = mix(rgb(p), c, s);
        const float hides = float(p >> 24);
        p = (layer ? clip(hides + (255.0f - hides) * s) << 24 : 0u) | clip(q.r) << 16 | clip(q.g) << 8 | clip(q.b);
    }
    // Calls f(x, y, dx, dy) for each fine pixel of the square around a point.
    template <class F> void around(float cx, float cy, float r, F&& f) {
        int x0, y0, x1, y1;
        if (!cut(cx, cy, r, x0, y0, x1, y1)) return;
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

// Light on what is there: strong on the drawings, a haze on the dark.
void shine(Canvas& c, float cx, float cy, float r, Rgb tint, float s) {
    c.around(cx, cy, r, [&](int x, int y, float dx, float dy) {
        const float q = 1.0f - (dx * dx + dy * dy) / (r * r);
        if (q <= 0.0f) return;
        const Rgb own = rgb(c.at(x, y));
        const float power = q * q * s;
        c.light(x, y, {tint.r * (0.30f + own.r / 420.0f), tint.g * (0.30f + own.g / 420.0f), tint.b * (0.30f + own.b / 420.0f)}, power);
    });
}

// 0.7 to 1, never twice the same: a flame's.
float flicker(double t, int slot) {
    const double a = t + slot * 37.0;
    return float(0.85 + 0.07 * std::sin(a * 0.23) + 0.05 * std::sin(a * 0.61 + 1.0) + 0.03 * std::sin(a * 1.37 + 2.0));
}

// A little heart, its middle at 0, 0, about 2 across.
bool in_heart(float x, float y) {
    x = std::abs(x) * 1.15f;
    y = -y * 1.1f + 0.1f;
    const float a = x * x + y * y - 0.75f;
    return a * a * a - x * x * y * y * y < 0.0f;
}

// How far something thrown at speed 1 has gone after `age` frames, the air slowing it down.
float thrown(float age, float drag) { return (1.0f - std::exp(-drag * age)) / drag; }

bool is_barrel(int code) { return code >= 0x15 && code <= 0x1B; }
bool is_fire(int code) { return code == 0x3D || code == 0x3E || code == 0x4D || code == 0x4E; }
bool is_drum_fire(int code) { return code >= 0x40 && code <= 0x43; }
bool is_hammer(int code) { return code == 0x1E || code == 0x1F; }

constexpr float kHeartSide = 16.0f, kBreakFrames = 22.0f;
constexpr double kBeat = 44.0; // frames
constexpr uint16_t kAlive = 0x6200;

constexpr float kPlankFall = 0.075f, kPlankDrag = 0.03f, kSparkDrag = 0.07f;

// A cloud of dust, or a spark, at time t, z fine pixels per game pixel.
void cloud(Canvas& c, const DonkeyKongFx::Dust& d, double t, float z, float thick, Rgb tint) {
    const float age = float(t - d.born);
    if (age < 0.0f || age >= d.life) return;
    const float u = age / d.life, far = thrown(age, 0.05f);
    const float r = d.size * (0.6f + 1.3f * std::sqrt(u)) * z;
    const float strength = thick * (1.0f - u) * std::min(1.0f, age / 3.0f);
    c.around((d.x + d.vx * far) * z, (d.y + d.vy * far) * z, r, [&](int x, int y, float dx, float dy) {
        const float q = 1.0f - (dx * dx + dy * dy) / (r * r);
        if (q > 0.0f) c.cover(x, y, {tint.r, tint.g, tint.b}, q * strength);
    });
}

void spark(Canvas& c, const DonkeyKongFx::Spark& s, double t, float z) {
    const float age = float(t - s.born);
    if (age < 0.0f || age >= s.life) return;
    const float u = age / s.life, far = thrown(age, kSparkDrag);
    const Rgb own = rgb(s.colour), hot{255.0f, 250.0f, 230.0f};
    const Rgb now = mix(hot, own, std::min(1.0f, u * 4.0f)); // white-hot, then its colour
    c.glow((s.x + s.vx * far) * z, (s.y + s.vy * far + s.fall * age * age / 2.0f) * z,
           s.size * z * (1.25f - 0.5f * u), now, 1.3f * (1.0f - u * u));
}

} // namespace

void DonkeyKongFx::reset() {
    sparks_.clear();
    planks_.clear();
    blasts_.clear();
    dust_.clear();
    puffs_.clear();
    motes_.clear();
    lamps_.clear();
    heart_ = 0;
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

// The fires and the hammers of this frame.
void DonkeyKongFx::light_up(const DonkeyKong& dk, const DonkeyKong::SpriteList& now) {
    lamps_.clear();
    hammer_left_ = float(dk.hammer_left());
    for (int i = 0; i < DonkeyKong::kSlots; ++i) {
        const uint8_t* s = &now[size_t(i) * 4];
        const int code = s[1] & 0x7F;
        if (!s[0] || i == DonkeyKongMario::kSlot) continue;
        if (is_hammer(code)) {
            const bool held = hammer_left_ > 0.0f && std::abs(DonkeyKong::sprite_x(s) - DonkeyKong::sprite_x(&now[size_t(DonkeyKongMario::kSlot) * 4])) <= 17 &&
                              std::abs(DonkeyKong::sprite_y(s) - DonkeyKong::sprite_y(&now[size_t(DonkeyKongMario::kSlot) * 4])) <= 17;
            lamps_.push_back({i, 8.0f, 10.0f, held ? 26.0f : 17.0f, held ? 0.75f : 0.38f, 0xFFC45Au, held});
            continue;
        }
        const bool drum = is_drum_fire(code);
        if (!drum && !is_fire(code)) continue;
        // Its own colour, without its white: they turn blue before the hammer.
        std::array<uint32_t, 256> picture;
        dk.sprite_upright(s, picture.data(), kClear);
        float red = 0.0f, green = 0.0f, blue = 0.0f;
        for (const uint32_t v : picture) {
            if (v == kClear) continue;
            const Rgb c = rgb(v);
            const float vivid = std::max({c.r, c.g, c.b}) - std::min({c.r, c.g, c.b});
            red += c.r * vivid;
            green += c.g * vivid;
            blue += c.b * vivid;
        }
        const float most = std::max({red, green, blue, 1.0f});
        const uint32_t colour = clip(red * 255.0f / most) << 16 | clip(green * 255.0f / most) << 8 | clip(blue * 255.0f / most);
        lamps_.push_back({i, 8.0f, drum ? 11.0f : 9.0f, drum ? 46.0f : 30.0f, drum ? 0.95f : 0.85f, colour, false});
    }
}

void DonkeyKongFx::follow_heart(const DonkeyKong& dk, const uint8_t* heart, double born) {
    const int code = DonkeyKong::heart(heart) ? heart[1] & 0x7F : 0;
    if (code == heart_) return;
    const bool breaks = heart_ == 0x76 && code == 0x77;
    if (!heart_) heart_born_ = born;
    heart_ = code;
    if (!code) return;
    heart_x_ = float(DonkeyKong::sprite_x(heart));
    heart_y_ = float(DonkeyKong::sprite_y(heart));
    dk.sprite_upright(heart, heart_picture_.data(), kClear);
    heart_half_.fill(0);
    if (code != 0x77) return;
    heart_broken_ = breaks ? born : born - double(kBreakFrames);
    // Its two pieces: the left one, all that holds to its first dot.
    std::vector<int> reach;
    for (int x = 0; x < 16 && reach.empty(); ++x)
        for (int y = 0; y < 16 && reach.empty(); ++y)
            if (heart_picture_[size_t(y * 16 + x)] != kClear) reach.push_back(y * 16 + x);
    for (size_t i = 0; i < 256; ++i) heart_half_[i] = heart_picture_[i] != kClear ? 2 : 0;
    while (!reach.empty()) {
        const int at = reach.back();
        reach.pop_back();
        if (heart_half_[size_t(at)] != 2) continue;
        heart_half_[size_t(at)] = 1;
        for (int y = std::max(0, at / 16 - 1); y <= std::min(15, at / 16 + 1); ++y)
            for (int x = std::max(0, at % 16 - 1); x <= std::min(15, at % 16 + 1); ++x) reach.push_back(y * 16 + x);
    }
    if (!breaks) return;
    ++hearts_;
    for (int i = 0; i < 22; ++i) { // shards, from the crack
        const float a = random(0.0f, kTurn), speed = random(0.3f, 1.4f);
        motes_.push_back({heart_x_ + 8.0f, heart_y_ + random(3.0f, 13.0f), std::cos(a) * speed, std::sin(a) * speed - 0.4f, 0.045f,
                          i % 3 ? 0xF057E8u : 0xFFC8FAu, born, random(24.0f, 46.0f), random(0.7f, 1.2f)});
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
    light_up(dk, now);
    follow_heart(dk, &now[size_t(DonkeyKong::kHeartSlot) * 4], born);
    // Back on his feet.
    const uint8_t* him = &now[size_t(DonkeyKongMario::kSlot) * 4];
    const uint8_t* was = &list_[size_t(DonkeyKongMario::kSlot) * 4];
    if (valid_ && dk.peek(kAlive) && him[0] && (him[1] & 0x7F) == 0x0F && (was[1] & 0x7F) == 0x0E) { // his landing, after a jump
        ++landings_;
        const float x = float(DonkeyKong::sprite_x(him)) + 8.0f, y = float(DonkeyKong::sprite_y(him)) + 15.5f;
        for (int i = 0; i < 12; ++i) {
            const float side = i % 2 ? 1.0f : -1.0f;
            puffs_.push_back({x + side * random(2.0f, 6.0f), y - random(0.0f, 1.0f), side * random(0.25f, 0.95f), random(-0.22f, -0.03f),
                              random(1.8f, 3.4f), random(18.0f, 32.0f), born});
        }
    }
    auto gone = [&](const auto& e, double life) { return double(f) - e.born > life; };
    std::erase_if(sparks_, [&](const Spark& e) { return gone(e, e.life); });
    std::erase_if(planks_, [&](const Plank& e) { return gone(e, kPlankFrames); });
    std::erase_if(blasts_, [&](const Blast& e) { return gone(e, kRingFrames); });
    std::erase_if(dust_, [&](const Dust& e) { return gone(e, e.life); });
    std::erase_if(puffs_, [&](const Dust& e) { return gone(e, e.life); });
    std::erase_if(motes_, [&](const Spark& e) { return gone(e, e.life); });
    list_ = now;
    frame_ = f;
    valid_ = true;
}

void DonkeyKongFx::draw_heart(double t, int k, std::vector<uint32_t>& out) const {
    if (!heart_) return;
    Canvas c{{out, kW * k, kH * k}};
    const float z = float(k), age = float(std::max(0.0, t - heart_born_)), cx = heart_x_ + 8.0f, cy = heart_y_ + 8.0f;
    const Rgb pink{240.0f, 87.0f, 232.0f};
    if (heart_ == 0x76) {
        // Little ones going up.
        constexpr int kEvery = 13;
        constexpr float kLife = 58.0f;
        for (int n = std::max(0, int((age - kLife) / kEvery)); float(n * kEvery) + 10.0f <= age; ++n) {
            const float a = age - float(n * kEvery) - 10.0f, u = a / kLife;
            if (u >= 1.0f) continue;
            const float side = n % 2 ? 1.0f : -1.0f, r = (1.7f + 0.5f * float(n * 7 % 3)) * std::min(1.0f, a / 8.0f);
            const float x = cx + side * (5.0f + float(n * 5 % 4)) + 1.8f * std::sin(a * 0.11f + float(n)), y = cy - 2.0f - 22.0f * u;
            c.around(x * z, y * z, r * z * 1.3f, [&](int px, int py, float dx, float dy) {
                if (in_heart(dx / (r * z), dy / (r * z))) c.cover(px, py, mix({255.0f, 170.0f, 245.0f}, pink, u), 1.0f - u * u);
            });
        }
        // It springs up, then beats, twice each time.
        const float grown = age < 16.0f ? 1.0f - std::exp(-age * 0.32f) * std::cos(age * 0.42f) : 1.0f;
        const float beat = float(std::fmod(double(age), kBeat));
        auto knock = [&](float from) { return beat < from ? 0.0f : std::exp(-(beat - from) * 0.28f) * std::min(1.0f, (beat - from) / 2.0f); };
        const float pulse = age < 16.0f ? 0.0f : knock(0.0f) + 0.7f * knock(11.0f), scale = std::max(0.05f, grown * (1.0f + 0.26f * pulse));
        c.glow(cx * z, cy * z, (17.0f + 5.0f * pulse) * z, pink, 0.30f + 0.35f * pulse);
        c.around(cx * z, cy * z, kHeartSide * 0.75f * scale * z, [&](int px, int py, float dx, float dy) {
            const int x = int(std::floor(8.0f + dx / (scale * z))), y = int(std::floor(8.0f + dy / (scale * z)));
            if (x < 0 || x > 15 || y < 0 || y > 15) return;
            const uint32_t v = heart_picture_[size_t(y * 16 + x)];
            if (v != kClear) c.cover(px, py, rgb(v), 1.0f);
        });
        return;
    }
    // Broken: the pieces lean apart about its point, with a last shiver.
    const float since = float(std::max(0.0, t - heart_broken_)), u = std::min(1.0f, since / kBreakFrames);
    const float open = 1.0f - (1.0f - u) * (1.0f - u), shiver = std::exp(-since * 0.09f) * std::sin(since * 0.5f) * 0.10f;
    if (since < 10.0f) c.glow(cx * z, cy * z, 20.0f * z, {255.0f, 200.0f, 250.0f}, 0.8f * (1.0f - since / 10.0f));
    for (int half = 1; half <= 2; ++half) {
        const float side = half == 1 ? -1.0f : 1.0f, a = side * (0.20f * open + shiver), ca = std::cos(a), sa = std::sin(a);
        const float ox = side * 0.8f * open, oy = 1.2f * open, pivot = 14.5f;
        c.around(cx * z, cy * z, kHeartSide * z, [&](int px, int py, float dx, float dy) {
            const float rx = dx / z - ox, ry = dy / z + 8.0f - pivot - oy;
            const int x = int(std::floor(8.0f + rx * ca + ry * sa)), y = int(std::floor(pivot + ry * ca - rx * sa));
            if (x < 0 || x > 15 || y < 0 || y > 15 || heart_half_[size_t(y * 16 + x)] != half) return;
            c.cover(px, py, mix(rgb(heart_picture_[size_t(y * 16 + x)]), {120.0f, 60.0f, 130.0f}, 0.35f * open), 1.0f);
        });
    }
}

void DonkeyKongFx::lamp_at(const Lamp& l, const DonkeyKongMotion& motion, double t, float& x, float& y, float& strength) const {
    DonkeyKongMotion::Place at = motion.place(l.slot, t);
    x = l.x;
    y = l.y;
    strength = l.strength * flicker(t, l.slot);
    if (l.held) {
        double hx = 0.0, hy = 0.0;
        if (motion.mario().hammer_head(t, hx, hy)) {
            at = motion.place(DonkeyKongMario::kSlot, t);
            x = float(hx);
            y = float(hy);
        }
        // Its last two seconds: it goes on and off.
        strength = l.strength * (hammer_left_ < 0.24f ? 0.55f + 0.45f * float(std::sin(t * 0.45)) : 0.9f + 0.1f * float(std::sin(t * 0.2)));
    } else if (l.radius < 20.0f) { // waiting to be taken
        strength = l.strength * (0.65f + 0.35f * float(std::sin(t * 0.07 + l.slot)));
    }
    x += float(at.x);
    y += float(at.y);
}

std::vector<DonkeyKongFx::Shine> DonkeyKongFx::shines(const DonkeyKongMotion& motion, double t) const {
    std::vector<Shine> out;
    const auto add = [&](float x, float y, uint32_t colour, float much, bool blast) {
        const Rgb c = rgb(colour);
        much /= 255.0f;
        out.push_back({x, y, {c.r * much, c.g * much, c.b * much}, blast});
    };
    for (const Lamp& l : lamps_) {
        float x, y, s;
        lamp_at(l, motion, t, x, y, s);
        // On the bezel nothing beats that fast.
        add(x, y, l.colour, l.held ? l.strength * 0.8f : s, false);
    }
    for (const Blast& b : blasts_)
        if (const float left = 1.0f - (float(t - b.born) + 1.0f) / float(kRingFrames); left > 0.0f && left <= 1.0f)
            add(b.x, b.y, b.colour, left * std::sqrt(left) * b.scale, true);
    return out;
}

void DonkeyKongFx::draw(const DonkeyKongMotion& motion, double t, int k, std::vector<uint32_t>& out) const {
    Canvas c{{out, kW * k, kH * k}};
    if (out.size() != size_t(c.w) * size_t(c.h)) return;
    const float z = float(k);
    if (lights) {
        for (const Lamp& l : lamps_) {
            float x, y, s;
            lamp_at(l, motion, t, x, y, s);
            shine(c, x * z, y * z, l.radius * z, rgb(l.colour), s);
        }
        for (const Dust& d : puffs_) cloud(c, d, t, z, 0.46f, {205.0f, 196.0f, 188.0f});
        draw_heart(t, k, out);
        for (const Spark& s : motes_) spark(c, s, t, z);
    }
    if (explosions) draw_explosions(c, t, k);
}

bool DonkeyKongFx::spill(double t, int k, std::vector<uint32_t>& out, SpillBox& box) const {
    box = {};
    if (!explosions || (dust_.empty() && planks_.empty() && sparks_.empty() && blasts_.empty())) return false;
    return draw_spilt(kW * k, kH * k, k, out, box, [&](SpillCanvas& to) { draw_explosions(to, t, k); });
}

void DonkeyKongFx::draw_explosions(SpillCanvas& to, double t, int k) const {
    Canvas c{to};
    const float z = float(k);
    for (const Dust& d : dust_) cloud(c, d, t, z, 0.42f, {190.0f, 170.0f, 150.0f});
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
    for (const Spark& s : sparks_) spark(c, s, t, z);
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
