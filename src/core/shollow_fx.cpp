#include "core/shollow_fx.h"

#include "core/blast_paint.h"

#include <algorithm>
#include <cmath>

namespace ae {

using namespace blast_paint;

namespace {

constexpr float kTurn = 6.2831853f;
constexpr int kW = SatansHollow::kScreenWidth, kH = SatansHollow::kScreenHeight, kSide = SatansHollow::kSpriteSize;
// The pixels are half the size of the other games': everything is twice as far.
constexpr float kSparkDrag = 0.06f, kPieceDrag = 0.025f;
constexpr float kFlashFrames = 9.0f, kRingFrames = 24.0f;
constexpr float kBallFrames = 34.0f; // a fireball
constexpr float kBurnFrames = 150.0f; // the ship's fire goes down over this
constexpr float kSatan = 2.2f, kShip = 2.6f, kDemon = 1.0f, kSmall = 0.6f; // how large

} // namespace

void ShollowFx::reset() {
    sparks_.clear();
    pieces_.clear();
    blasts_.clear();
    flashes_.clear();
    burning_ = wreck_ = false;
    valid_ = false;
}

float ShollowFx::random(float from, float to) {
    seed_ = seed_ * 1664525u + 1013904223u;
    return from + (to - from) * float(seed_ >> 8) / float(1 << 24);
}

// Its own dots fly apart, each from where it was.
void ShollowFx::burst(const SatansHollow& s, const SatansHollow::Sprite& what, float scale, bool fire, double born) {
    const float cx = float(what.x) + kSide / 2.0f, cy = float(what.y) + kSide / 2.0f, size = std::sqrt(scale);
    const auto palette = s.palette();
    const uint32_t hot[2] = {0xFFD060u, 0xFFFFE0u};
    int seen = 0;
    float red = 0.0f, green = 0.0f, blue = 0.0f;
    for (int y = 0; y < kSide; ++y)
        for (int x = 0; x < kSide; ++x) {
            const uint8_t dot = s.sprite_dot(what.code, x, y);
            if (!(dot & 7)) continue;
            uint32_t colour = palette[s.dot_colour(dot, what.x + x, what.y + y)];
            const Rgb own = rgb(colour);
            if (own.r + own.g + own.b < 90.0f) continue; // black ones would be soot
            red += own.r;
            green += own.g;
            blue += own.b;
            if (seen++ % 2 != 0 || !explosions) continue;
            if (sparks_.size() % 3 == 0) colour = hot[sparks_.size() % 2];
            const float dx = float(x) + 0.5f - kSide / 2.0f, dy = float(y) + 0.5f - kSide / 2.0f;
            const float a = std::atan2(dy, dx) + random(-0.5f, 0.5f), speed = random(0.5f, 4.2f) * size;
            sparks_.push_back({cx + dx, cy + dy, std::cos(a) * speed, std::sin(a) * speed, colour, born, random(16.0f, 36.0f) * size, random(1.3f, 2.5f)});
        }
    const float n = float(std::max(seen, 1));
    const Rgb own = mix({red / n, green / n, blue / n}, {255.0f, 185.0f, 80.0f}, 0.7f);
    const uint32_t colour = clip(own.r) << 16 | clip(own.g) << 8 | clip(own.b);
    flashes_.push_back({cx, cy, size, colour, born, fire ? 60.0f : 28.0f * size});
    if (!explosions) return; // the game's own drawings
    blasts_.push_back({cx, cy, scale, colour, born, fire});
    if (!fire) return;
    for (int i = 0; i < 16; ++i) { // upwards mostly
        const float a = kTurn * (float(i) + random(-0.3f, 0.3f)) / 16.0f, speed = random(1.4f, 4.6f);
        pieces_.push_back({cx, cy, std::cos(a) * speed, std::sin(a) * speed - 0.8f, born, random(36.0f, 70.0f)});
    }
}

void ShollowFx::update(const SatansHollow& s, const ShollowMotion& motion) {
    const uint64_t f = s.frame_count();
    if (valid_ && f != frame_ + 1) reset(); // a state, a rewind
    const bool follows = valid_;
    valid_ = true;
    frame_ = f;
    const double now = double(f);
    std::erase_if(sparks_, [&](const Spark& p) { return now - p.born > p.life + 1.0; });
    std::erase_if(pieces_, [&](const Piece& p) { return now - p.born > p.life + 1.0; });
    std::erase_if(blasts_, [&](const Blast& b) { return now - b.born > (kBallFrames + 4.0f) * std::max(1.0f, b.scale); });
    std::erase_if(flashes_, [&](const Flash& p) { return now - p.born > p.life + 1.0; });

    bool ship_burns = false;
    for (int k = 0; k < SatansHollow::kSlots; ++k) {
        const ShollowMotion::Slot& slot = motion.slots()[size_t(k)];
        const SatansHollow::Sprite was = before_[size_t(k)];
        before_[size_t(k)] = slot.now;
        if (slot.what != ShollowMotion::Thing::Blast) continue;
        const bool ship = k == SatansHollow::kShipSlot;
        if (ship) {
            ship_burns = true;
            if (!wreck_) fire_since_ = now;
            fire_x_ = float(slot.now.x) + kSide / 2.0f;
            fire_y_ = float(slot.now.y) + kSide / 2.0f;
            if (wreck_) continue;
        }
        if (!follows || !slot.fresh) continue;
        // What was there is what is hit, where it now blows up.
        SatansHollow::Sprite what = slot.now;
        if (was.shown()) what.code = was.code;
        const auto kind = was.shown() ? SatansHollow::thing(was.code) : ShollowMotion::Thing::None;
        const bool satan = kind == ShollowMotion::Thing::Satan;
        const bool demon = kind == ShollowMotion::Thing::Demon || kind == ShollowMotion::Thing::RedDemon;
        (ship ? ships_ : satan ? satans_ : hits_)++;
        burst(s, what, ship ? kShip : satan ? kSatan : demon ? kDemon : kSmall, ship || satan, now);
    }
    wreck_ = ship_burns;
    burning_ = ship_burns && explosions;
}

std::vector<ShollowFx::Shine> ShollowFx::shines(double t) const {
    std::vector<Shine> out;
    const auto add = [&](float x, float y, float size, Rgb own, float much) {
        out.push_back({x, y, size, {own.r / 255.0f * much, own.g / 255.0f * much, own.b / 255.0f * much}});
    };
    for (const Flash& p : flashes_) {
        const float age = float(t - p.born) + 1.0f, left = 1.0f - age / p.life;
        // White hot at first, then its own colour, going out.
        if (age >= 0.0f && left > 0.0f) add(p.x, p.y, p.size, mix(rgb(p.colour), {255.0f, 236.0f, 200.0f}, left * left * 0.35f), left * std::sqrt(left));
    }
    if (wreck_) { // the ship goes on burning
        const float age = std::max(0.0f, float(t - fire_since_) + 1.0f);
        const float low = 1.0f - 0.75f * std::min(1.0f, age / kBurnFrames), flicker = 1.0f + 0.14f * std::sin(0.8f * age) + 0.08f * std::sin(1.7f * age);
        add(fire_x_, fire_y_, std::sqrt(kShip), {255.0f, 125.0f, 36.0f}, 0.40f * low * flicker);
    }
    return out;
}

void ShollowFx::draw_lights(const ShollowMotion& motion, double t, SpillCanvas& c, float k) const {
    using Thing = ShollowMotion::Thing;
    float shield_x = 0.0f, shield_y = 0.0f;
    int shield = 0;
    for (int i = 0; i < SatansHollow::kSlots; ++i) {
        const ShollowMotion::Slot& slot = motion.slots()[size_t(i)];
        if (slot.what == Thing::None) continue;
        const ShollowMotion::Place p = motion.place(slot, t);
        const float x = (float(p.x) + kSide / 2.0f) * k, y = (float(p.y) + kSide / 2.0f) * k;
        // Flames are never still.
        const float flicker = 1.0f + 0.14f * std::sin(0.55f * float(t) + 1.7f * float(i)) + 0.08f * std::sin(1.3f * float(t) + 2.9f * float(i));
        auto glow = [&](float cx, float cy, float radius, Rgb own, float strength) { c.light(cx, cy, radius * k, own.r, own.g, own.b, strength); };
        switch (slot.what) {
        case Thing::Shot: { // its dots are in the top left quarter of its picture
            const float sx = (float(p.x) + 1.5f) * k, sy = (float(p.y) + 8.0f) * k;
            glow(sx, sy, 9.0f, {255.0f, 240.0f, 170.0f}, 0.45f);
            glow(sx, sy, 24.0f, {255.0f, 190.0f, 80.0f}, 0.24f);
            break;
        }
        case Thing::Bomb:
            glow((float(p.x) + 5.5f) * k, (float(p.y) + 11.0f) * k, 26.0f, {255.0f, 110.0f, 50.0f}, 0.26f * flicker);
            break;
        case Thing::Egg: glow(x, y, 26.0f, {255.0f, 240.0f, 90.0f}, 0.2f); break;
        case Thing::Spear: glow((float(p.x) + 7.0f) * k, y, 30.0f, {255.0f, 220.0f, 90.0f}, 0.26f * flicker); break;
        case Thing::Flame: glow(x, y, 50.0f, {255.0f, 130.0f, 40.0f}, 0.17f * flicker); break;
        case Thing::Satan: glow(x, y, 46.0f, {255.0f, 60.0f, 30.0f}, 0.28f * flicker); break;
        case Thing::Debris: glow(x, y, 9.0f, {255.0f, 170.0f, 70.0f}, 0.3f * flicker); break;
        case Thing::Shield:
            shield_x += x;
            shield_y += y;
            ++shield;
            break;
        default: break;
        }
    }
    if (shield != 4) return;
    // A thin mist of light along the shield, that breathes.
    shield_x /= 4.0f;
    shield_y /= 4.0f;
    const float half_w = 27.0f * k, half_h = 31.0f * k, breath = 0.85f + 0.15f * std::sin(0.5f * float(t));
    for (int i = 0; i < 28; ++i) {
        const float a = kTurn * float(i) / 28.0f, px = std::cos(a), py = std::sin(a);
        // Rounder than an ellipse at its corners, as the game's.
        const float px_far = std::copysign(std::pow(std::abs(px), 0.8f), px), py_far = std::copysign(std::pow(std::abs(py), 0.8f), py);
        c.light(shield_x + px_far * half_w, shield_y + py_far * half_h, 13.0f * k, 120.0f, 190.0f, 255.0f, 0.2f * breath);
    }
    c.light(shield_x, shield_y, 44.0f * k, 90.0f, 150.0f, 255.0f, 0.16f * breath);
}

void ShollowFx::draw(const SatansHollow& s, const ShollowMotion& motion, double t, int k, std::vector<uint32_t>& out) const {
    if (s.turned_over()) return;
    SpillCanvas c{out, kW * k, kH * k};
    if (lights) draw_lights(motion, t, c, float(k));
    draw_explosions(c, t, float(k));
}

bool ShollowFx::spill(double t, int k, std::vector<uint32_t>& out, SpillBox& box) const {
    if (!active()) {
        box = {};
        return false;
    }
    return draw_spilt(kW * k, kH * k, k, out, box, [&](SpillCanvas& c) { draw_explosions(c, t, float(k)); });
}

void ShollowFx::draw_explosions(SpillCanvas& c, double t, float s) const {
    if (burning_) { // the ship's wreck: flames that rise, lower and lower
        const float age = std::max(0.0f, float(t - fire_since_) + 1.0f), high = 1.0f - 0.55f * std::min(1.0f, age / kBurnFrames);
        const float x = fire_x_ * s, y = (fire_y_ + 6.0f) * s;
        c.light(x, y, 70.0f * high * s, 255.0f, 130.0f, 40.0f, 0.4f * (1.0f + 0.12f * std::sin(0.8f * age)));
        for (int layer = 0; layer < 3; ++layer) {
            const Rgb own = layer == 0 ? Rgb{225.0f, 60.0f, 20.0f} : layer == 1 ? Rgb{255.0f, 150.0f, 40.0f} : Rgb{255.0f, 240.0f, 170.0f};
            const float inner = 1.0f - 0.3f * float(layer);
            for (int i = 0; i < 9; ++i) { // each flame rises, thins out and begins again
                const float life = 17.0f + float(i * 5 % 7), u = std::fmod(age + float(i) * 6.3f, life) / life;
                const float side = (float(i) - 4.0f) * 2.6f * (1.0f - 0.55f * u) + 1.6f * std::sin(0.35f * age + 2.0f * float(i));
                ball(c, x + side * high * inner * s, y - 38.0f * u * high * inner * s, 8.5f * (1.0f - 0.85f * u) * high * inner * s, own, 0.92f);
            }
        }
    }
    for (const Blast& b : blasts_) {
        const float age = float(t - b.born) + 1.0f;
        if (age < 0.0f) continue;
        const float x = b.x * s, y = b.y * s, size = std::sqrt(b.scale);
        const Rgb own = rgb(b.colour);
        const float flash = 1.0f - age / (kFlashFrames * b.scale);
        if (flash > 0.0f) {
            const float r = (13.0f + 11.0f * (1.0f - flash)) * size * s;
            c.light(x, y, r * 3.2f, own.r, own.g, own.b, 0.55f * flash);
            ball(c, x, y, r * (0.5f + 0.5f * flash), mix(own, {255.0f, 252.0f, 235.0f}, flash), flash);
        }
        if (b.fire && age < kBallFrames) {
            const float left = std::min(1.0f, (kBallFrames - age) / (0.6f * kBallFrames)), u = age / kBallFrames;
            for (int i = 0; i < 9; ++i) {
                const float a = kTurn * float(i) / 9.0f + 0.12f * age, r = (12.0f + 14.0f * u + 4.0f * std::sin(0.9f * age + 2.4f * float(i))) * s;
                ball(c, x + std::cos(a) * r, y + std::sin(a) * r - 8.0f * u * s, 15.0f * (1.0f - 0.4f * u) * s,
                     {255.0f, 120.0f + 60.0f * std::sin(0.7f * age + float(i)), 30.0f}, 0.85f * left);
            }
            ball(c, x, y, 20.0f * (1.0f - 0.5f * u) * s, {255.0f, 205.0f, 80.0f}, left);
            ball(c, x, y, 11.0f * (1.0f - 0.6f * u) * s, {255.0f, 250.0f, 225.0f}, left);
        }
        const float u = age / (kRingFrames * size);
        if (u < 1.0f)
            ring(c, x, y, 54.0f * size * s * (1.0f - (1.0f - u) * (1.0f - u)), (1.8f + 3.0f * (1.0f - u)) * s, mix(own, {255.0f, 245.0f, 220.0f}, 0.5f),
                 (1.0f - u) * (1.0f - u) * 0.8f);
    }
    for (const Piece& p : pieces_) {
        const float age = float(t - p.born) + 1.0f;
        if (age < 0.0f || age > p.life) continue;
        const float left = 1.0f - age / p.life;
        for (int i = 6; i >= 0; --i) { // the trail, then the piece
            const float a = age - 1.4f * float(i);
            if (a < 0.0f) continue;
            const float gone = thrown(a, kPieceDrag);
            const Rgb fire = i ? mix({255.0f, 170.0f, 60.0f}, {190.0f, 40.0f, 20.0f}, float(i) / 6.0f) : Rgb{255.0f, 235.0f, 170.0f};
            // They fall back a little.
            ball(c, (p.x + p.vx * gone) * s, (p.y + p.vy * gone + 0.012f * a * a) * s, (3.7f - 0.4f * float(i)) * s * (0.4f + 0.6f * left), fire,
                 (i ? 0.55f : 1.0f) * std::min(1.0f, 2.0f * left));
        }
    }
    for (const Spark& p : sparks_) {
        const float age = float(t - p.born) + 1.0f;
        if (age < 0.0f || age > p.life) continue;
        const float left = 1.0f - age / p.life, gone = thrown(age, kSparkDrag);
        ball(c, (p.x + p.vx * gone) * s, (p.y + p.vy * gone) * s, p.size * s * (0.4f + 0.6f * left),
             mix(rgb(p.colour), {255.0f, 250.0f, 230.0f}, left * left * 0.6f), std::min(1.0f, 1.8f * left));
    }
}

} // namespace ae
