#include "core/spiders_fx.h"

#include <algorithm>
#include <cmath>

namespace ae {

namespace {

constexpr float kTurn = 6.2831853f;
constexpr int kW = Spiders::kScreenWidth, kH = Spiders::kScreenHeight;
constexpr float kSparkDrag = 0.06f, kPieceDrag = 0.025f;
constexpr float kFlashFrames = 9.0f, kRingFrames = 22.0f;
constexpr float kFireFrames = 20.0f; // from the ship's sound to the game's first drawing of its explosion

struct Rgb {
    float r, g, b;
};
Rgb rgb(uint32_t c) { return {float(c >> 16 & 255), float(c >> 8 & 255), float(c & 255)}; }
Rgb mix(Rgb a, Rgb b, float u) { return {a.r + (b.r - a.r) * u, a.g + (b.g - a.g) * u, a.b + (b.b - a.b) * u}; }
uint32_t clip(float v) { return uint32_t(std::clamp(v, 0.0f, 255.0f)); }

// Covers: s 1 hides what is under.
void cover(SpillCanvas& c, int x, int y, Rgb own, float s) {
    uint32_t& p = c.at(x, y);
    s = std::clamp(s, 0.0f, 1.0f);
    const Rgb q = mix(rgb(p), own, s);
    const float hides = float(p >> 24);
    p = (c.layer ? clip(hides + (255.0f - hides) * s) << 24 : 0u) | clip(q.r) << 16 | clip(q.g) << 8 | clip(q.b);
}

// A soft ball that hides what is behind.
void ball(SpillCanvas& c, float cx, float cy, float r, Rgb own, float s) {
    int x0, y0, x1, y1;
    if (r <= 0.0f || s <= 0.0f || !c.cut(cx, cy, r, x0, y0, x1, y1)) return;
    for (int y = y0; y <= y1; ++y)
        for (int x = x0; x <= x1; ++x) {
            const float dx = float(x) + 0.5f - cx, dy = float(y) + 0.5f - cy, q = 1.0f - (dx * dx + dy * dy) / (r * r);
            if (q > 0.0f) cover(c, x, y, own, std::min(1.0f, 1.6f * q) * s);
        }
}

// The shock wave: a thin circle.
void ring(SpillCanvas& c, float cx, float cy, float r, float wide, Rgb own, float s) {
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
float thrown(float age, float drag) { return (1.0f - std::exp(-drag * age)) / drag; }

struct Look {
    float scale;
    int sparks;
    uint32_t colours[3];
};
Look look(Spiders::Thing kind) {
    switch (kind) {
    case Spiders::Thing::NestBlast: return {1.25f, 84, {0xFF5030u, 0xFFD040u, 0x40FF60u}};
    case Spiders::Thing::DiverBlast: return {1.0f, 64, {0x50FF50u, 0xE8FF90u, 0xFFFFFFu}};
    case Spiders::Thing::WeaverBlast: return {1.1f, 72, {0xFF4040u, 0xFFFFFFu, 0xFFB060u}};
    case Spiders::Thing::BombBlast: return {0.6f, 30, {0x60FFFFu, 0xFFFF60u, 0xFFFFFFu}};
    default: return {0.5f, 24, {0x40E8FFu, 0x9CF6FFu, 0xFFFFFFu}}; // the web
    }
}

} // namespace

void SpidersFx::reset() {
    sparks_.clear();
    pieces_.clear();
    blasts_.clear();
    valid_ = false;
}

float SpidersFx::random(float from, float to) {
    seed_ = seed_ * 1664525u + 1013904223u;
    return from + (to - from) * float(seed_ >> 8) / float(1 << 24);
}

void SpidersFx::burst(float x, float y, float scale, int sparks, const uint32_t (&colours)[3], double born) {
    for (int i = 0; i < sparks; ++i) {
        const float a = random(0.0f, kTurn), speed = random(0.25f, 2.0f) * std::sqrt(scale);
        sparks_.push_back({x + std::cos(a) * random(0.0f, 4.0f), y + std::sin(a) * random(0.0f, 4.0f), std::cos(a) * speed, std::sin(a) * speed,
                           colours[i % 3], born, random(16.0f, 34.0f) * std::sqrt(scale), random(0.7f, 1.4f)});
    }
    const Rgb own = mix(rgb(colours[0]), {255.0f, 200.0f, 110.0f}, 0.4f);
    blasts_.push_back({x, y, scale, clip(own.r) << 16 | clip(own.g) << 8 | clip(own.b), born});
}

void SpidersFx::update(const Spiders& s, const SpidersMotion& motion) {
    const uint64_t f = s.frame_count();
    if (valid_ && f != frame_ + 1) reset(); // a state, a rewind
    valid_ = true;
    frame_ = f;
    const double now = double(f);
    std::erase_if(sparks_, [&](const Spark& p) { return now - p.born > p.life + 1.0; });
    std::erase_if(pieces_, [&](const Piece& p) { return now - p.born > p.life + 1.0; });
    std::erase_if(blasts_, [&](const Blast& b) { return now - b.born > (kRingFrames + 4.0f) * std::max(1.0f, b.scale); });

    for (const SpidersMotion::Thing& th : motion.things()) {
        const float x = float(th.now.left) + float(th.now.w) / 2.0f, y = float(th.now.top) + float(th.now.h) / 2.0f;
        if (th.kind == Spiders::Thing::Ship) {
            ship_x_ = x;
            ship_y_ = y;
        }
        if (!th.fresh || !Spiders::blast(th.kind)) continue;
        ++hits_;
        if (!explosions) continue;
        const Look l = look(th.kind);
        burst(x, y, l.scale, l.sparks, l.colours, now);
    }
    if (!s.events().blown && !s.events().demo_blown) return;
    ships_ += s.events().blown;
    if (!explosions) return;
    burst(ship_x_, ship_y_, 2.6f, 180, {0x40E0FFu, 0xFFE080u, 0xFFFFFFu}, now);
    blasts_.back().fire = true;
    for (int i = 0; i < 14; ++i) {
        // Upwards mostly: the ship is at the bottom of the picture.
        const float a = kTurn * (float(i) + random(-0.3f, 0.3f)) / 14.0f, speed = random(0.7f, 2.2f);
        pieces_.push_back({ship_x_, ship_y_, std::cos(a) * speed, std::sin(a) * speed - 0.4f, i % 2 ? 0xFFB040u : 0xC8F4FFu, now, random(36.0f, 66.0f)});
    }
}

void SpidersFx::draw(const SpidersMotion& motion, double t, int k, std::vector<uint32_t>& out) const {
    SpillCanvas c{out, kW * k, kH * k};
    const float s = float(k);
    if (lights)
        for (const SpidersMotion::Thing& th : motion.things()) {
            float radius = 0.0f;
            switch (th.kind) {
            case Spiders::Thing::Shot: radius = 9.0f; break;
            case Spiders::Thing::Bomb: radius = 4.0f + 0.8f * float(std::max(th.now.w, th.now.h)); break;
            case Spiders::Thing::Weaver: radius = 10.0f; break;
            case Spiders::Thing::Hatchling: radius = 4.5f; break;
            default: continue;
            }
            uint8_t colour = 0;
            for (uint8_t v : th.now.v) colour |= v;
            const Rgb own = mix(rgb(Spiders::shade(colour)), {255.0f, 255.0f, 255.0f}, 0.2f);
            const SpidersMotion::Place p = motion.place(th, t);
            // Bright close to it, then a wide glow that fades without an edge.
            const float wide = 1.5f * radius + 8.0f;
            c.light(float(p.x) * s, float(p.y) * s, radius * s, own.r, own.g, own.b, 0.34f);
            c.light(float(p.x) * s, float(p.y) * s, wide * s, own.r, own.g, own.b, 0.24f);
        }
    draw_explosions(c, t, s);
}

bool SpidersFx::spill(double t, int k, std::vector<uint32_t>& out, SpillBox& box) const {
    if (!active()) {
        box = {};
        return false;
    }
    return draw_spilt(kW * k, kH * k, k, out, box, [&](SpillCanvas& c) { draw_explosions(c, t, float(k)); });
}

std::vector<SpidersFx::Glow> SpidersFx::glows(double t) const {
    std::vector<Glow> out;
    if (!lights || !explosions) return out;
    for (const Blast& b : blasts_) {
        const float age = float(t - b.born) + 1.0f, lasts = b.fire ? 2.0f * kFireFrames : 1.4f * kRingFrames * std::max(1.0f, b.scale);
        if (age < 0.0f || age >= lasts) continue;
        // Up in three frames, then it dies down; the ship's fire flickers a little.
        const float left = 1.0f - age / lasts, up = std::min(1.0f, (age + 1.0f) / 3.0f);
        const Rgb own = b.fire ? Rgb{255.0f, 190.0f, 110.0f} : mix(rgb(b.colour), {255.0f, 255.0f, 255.0f}, 0.35f);
        const float size = std::sqrt(b.scale), power = up * left * left * (b.fire ? 1.0f - 0.08f * std::sin(0.9f * age) : std::min(1.0f, size));
        out.push_back({b.x, b.y, 60.0f * size, own.r / 255.0f, own.g / 255.0f, own.b / 255.0f, power});
    }
    return out;
}

std::array<float, 3> SpidersFx::lit(const std::vector<Glow>& glows, float x, float y) {
    std::array<float, 3> sum{};
    for (const Glow& g : glows) {
        const float dx = x - g.x, dy = y - g.y, far = (dx * dx + dy * dy) / (g.reach * g.reach);
        // As a lamp's, brought down to nothing at five times its reach.
        const float w = g.power * std::max(0.0f, 1.0f / (1.0f + far) - 1.0f / 26.0f);
        sum[0] += w * g.r;
        sum[1] += w * g.g;
        sum[2] += w * g.b;
    }
    return sum;
}

float SpidersFx::alarming(const std::vector<Glow>& glows, float x, float y, float& from_x, float& from_y) {
    float most = 0.0f;
    for (const Glow& g : glows) {
        const float dx = x - g.x, dy = y - g.y;
        const float w = g.power / (1.0f + (dx * dx + dy * dy) / (g.reach * g.reach)) * (g.reach > 90.0f ? 5.0f : 1.0f);
        if (w <= most) continue;
        most = w;
        from_x = g.x;
        from_y = g.y;
    }
    return most;
}

void SpidersFx::draw_explosions(SpillCanvas& c, double t, float s) const {
    for (const Blast& b : blasts_) {
        const float age = float(t - b.born) + 1.0f;
        if (age < 0.0f) continue;
        const float x = b.x * s, y = b.y * s, size = std::sqrt(b.scale);
        const Rgb own = rgb(b.colour);
        const float flash = 1.0f - age / (kFlashFrames * b.scale);
        if (flash > 0.0f) {
            const float r = (6.0f + 5.0f * (1.0f - flash)) * size * s;
            c.light(x, y, r * 3.2f, own.r, own.g, own.b, 0.55f * flash);
            ball(c, x, y, r * (0.5f + 0.5f * flash), mix(own, {255.0f, 252.0f, 235.0f}, flash), flash);
        }
        if (b.fire && age < 1.6f * kFireFrames) { // hides the ship, still whole on the bitmap
            const float left = std::min(1.0f, (1.6f * kFireFrames - age) / (0.6f * kFireFrames));
            for (int i = 0; i < 7; ++i) { // flames round it
                const float a = kTurn * float(i) / 7.0f + 0.21f * age, r = (6.0f + 2.0f * std::sin(0.9f * age + 2.4f * float(i))) * s;
                ball(c, x + std::cos(a) * r, y + std::sin(a) * r, 7.5f * s, {255.0f, 120.0f + 60.0f * std::sin(0.7f * age + float(i)), 30.0f}, 0.9f * left);
            }
            ball(c, x, y, (10.5f + std::sin(1.3f * age)) * s, {255.0f, 205.0f, 80.0f}, left);
            ball(c, x, y, 6.0f * s, {255.0f, 250.0f, 225.0f}, left);
        }
        const float u = age / (kRingFrames * size);
        if (u < 1.0f)
            ring(c, x, y, 26.0f * size * s * (1.0f - (1.0f - u) * (1.0f - u)), (1.0f + 1.6f * (1.0f - u)) * s, mix(own, {255.0f, 245.0f, 220.0f}, 0.5f),
                 (1.0f - u) * (1.0f - u) * 0.8f);
    }
    for (const Piece& p : pieces_) {
        const float age = float(t - p.born) + 1.0f;
        if (age < 0.0f || age > p.life) continue;
        for (int i = 5; i >= 0; --i) { // the trail, then the piece
            const float a = age - 1.6f * float(i);
            if (a < 0.0f) continue;
            const float gone = thrown(a, kPieceDrag), left = 1.0f - age / p.life;
            const Rgb fire = i ? mix({255.0f, 170.0f, 60.0f}, {190.0f, 40.0f, 20.0f}, float(i) / 5.0f) : rgb(p.colour);
            ball(c, (p.x + p.vx * gone) * s, (p.y + p.vy * gone) * s, (1.9f - 0.2f * float(i)) * s * (0.4f + 0.6f * left), fire,
                 (i ? 0.55f : 1.0f) * std::min(1.0f, 2.0f * left));
        }
    }
    for (const Spark& p : sparks_) {
        const float age = float(t - p.born) + 1.0f;
        if (age < 0.0f || age > p.life) continue;
        const float left = 1.0f - age / p.life, gone = thrown(age, kSparkDrag);
        ball(c, (p.x + p.vx * gone) * s, (p.y + p.vy * gone) * s, p.size * s * (0.35f + 0.65f * left),
             mix(rgb(p.colour), {255.0f, 250.0f, 230.0f}, left * left * 0.7f), std::min(1.0f, 1.8f * left));
    }
}

} // namespace ae
