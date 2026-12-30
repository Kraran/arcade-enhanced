#include "core/scramble_fx.h"

#include "core/blast_paint.h"

#include <algorithm>
#include <cmath>

namespace ae {

using namespace blast_paint;

namespace {

using Kind = Scramble::Blast::Kind;

constexpr float kTurn = 6.2831853f;
constexpr int kW = Scramble::kScreenWidth, kH = Scramble::kScreenHeight, kSide = Scramble::kSpriteSize;
constexpr float kSparkDrag = 0.06f, kPieceDrag = 0.025f;
constexpr float kFlashFrames = 8.0f, kRingFrames = 20.0f;
constexpr float kBallFrames = 30.0f;  // a fireball
constexpr float kBurnFrames = 110.0f; // the ship's fire goes down over this

float scale(Kind kind) {
    switch (kind) {
    case Kind::Bomb: return 0.35f;
    case Kind::Mystery: return 0.7f;
    case Kind::Tank: return 1.6f;
    case Kind::Base: return 3.2f;
    case Kind::Ship: return 2.4f;
    default: return 1.0f;
    }
}

} // namespace

void ScrambleFx::reset() {
    sparks_.clear();
    pieces_.clear();
    blasts_.clear();
    burning_ = valid_ = false;
}

float ScrambleFx::random(float from, float to) {
    seed_ = seed_ * 1664525u + 1013904223u;
    return from + (to - from) * float(seed_ >> 8) / float(1 << 24);
}

// Its own dots fly apart, each from where it was.
void ScrambleFx::burst(const Scramble& s, const Scramble::Blast& what, double ground, double born) {
    const float much = scale(what.kind), size = std::sqrt(much);
    const bool fire = what.kind != Kind::Bomb && what.kind != Kind::Mystery;
    const bool low = what.kind != Kind::Flyer && what.kind != Kind::Ship; // on the ground: upwards only
    const double x0 = double(what.x) + ground;
    const uint32_t hot[2] = {0xFFD060u, 0xFFFFE0u};
    // The ship is two drawings, one behind the other.
    const int halves = what.kind == Kind::Ship ? 2 : 1;
    int seen = 0;
    float red = 0.0f, green = 0.0f, blue = 0.0f;
    for (int half = 0; half < halves; ++half) {
        Scramble::Sprite p;
        p.code = uint8_t(what.code - half);
        const float aside = halves == 1 ? 0.0f : half ? -kSide / 2.0f : kSide / 2.0f;
        for (int y = 0; y < kSide; ++y)
            for (int x = 0; x < kSide; ++x) {
                const uint8_t dot = s.sprite_dot(p, x, y);
                if (!dot) continue;
                uint32_t colour = s.colour(half ? 0 : what.colour, dot);
                const Rgb own = rgb(colour);
                if (own.r + own.g + own.b < 90.0f) continue; // black ones would be soot
                red += own.r;
                green += own.g;
                blue += own.b;
                if (seen++ % 2 != 0) continue;
                if (sparks_.size() % 3 == 0) colour = hot[sparks_.size() % 2];
                const float dx = float(x) + 0.5f - kSide / 2.0f + aside, dy = float(y) + 0.5f - kSide / 2.0f;
                const float a = std::atan2(dy, dx) + random(-0.5f, 0.5f), speed = random(0.3f, 2.3f) * size;
                const float vy = std::sin(a) * speed;
                sparks_.push_back({std::cos(a) * speed, low ? -std::abs(vy) : vy, x0 + double(dx), what.y + dy, colour, born, random(14.0f, 30.0f) * size, random(0.7f, 1.3f)});
            }
    }
    if (what.kind == Kind::Bomb) // it has few dots: what it throws up
        for (int i = 0; i < 9; ++i) {
            const float a = kTurn * random(0.55f, 0.95f), speed = random(0.5f, 1.8f);
            sparks_.push_back({std::cos(a) * speed, std::sin(a) * speed, x0, what.y, hot[i % 2], born, random(10.0f, 20.0f), random(0.6f, 1.0f)});
        }
    const float n = float(std::max(seen, 1));
    const Rgb own = mix({red / n, green / n, blue / n}, {255.0f, 185.0f, 80.0f}, 0.7f);
    blasts_.push_back({x0, what.y, much, clip(own.r) << 16 | clip(own.g) << 8 | clip(own.b), born, fire});
    if (!fire) return;
    const int many = what.kind == Kind::Tank ? 10 : what.kind == Kind::Ship ? 16 : what.kind == Kind::Base ? 24 : 5;
    for (int i = 0; i < many; ++i) { // upwards mostly
        const float a = kTurn * (float(i) + random(-0.3f, 0.3f)) / float(many), speed = random(0.6f, 1.5f) * size, vy = std::sin(a) * speed;
        pieces_.push_back({std::cos(a) * speed, (low ? -std::abs(vy) : vy) - 0.4f, x0, what.y, born, random(26.0f, 44.0f) * size});
    }
}

void ScrambleFx::update(const Scramble& s, const ScrambleMotion& motion) {
    const uint64_t f = s.frame_count();
    if (valid_ && f != frame_ + 1) reset(); // a state, a rewind
    valid_ = true;
    frame_ = f;
    const double now = double(f), ground = motion.ground(now);
    std::erase_if(sparks_, [&](const Spark& p) { return now - p.born > p.life + 1.0; });
    std::erase_if(pieces_, [&](const Piece& p) { return now - p.born > p.life + 1.0; });
    std::erase_if(blasts_, [&](const Blast& b) { return now - b.born > (kBallFrames + 4.0f) * std::max(1.0f, b.scale); });
    burning_ = burning_ && explosions && s.ship_wrecked();
    for (const Scramble::Blast& what : s.blasts()) {
        const bool ship = what.kind == Kind::Ship;
        ++(ship ? ships_ : hits_);
        if (!explosions) continue;
        burst(s, what, ground, now);
        if (!ship) continue;
        burning_ = true;
        fire_x_ = double(what.x) + ground;
        fire_y_ = what.y;
        fire_since_ = now;
    }
}

void ScrambleFx::draw_lights(const ScrambleMotion& motion, double t, SpillCanvas& c, float k) const {
    using Thing = ScrambleMotion::Thing;
    const auto glow = [&](double x, double y, float radius, Rgb own, float strength) {
        c.light(float(x) * k, float(y) * k, radius * k, own.r, own.g, own.b, strength);
    };
    const float time = float(std::fmod(t, 6283.0));
    for (const ScrambleMotion::Shot& shot : motion.shots()) {
        if (!shot.now.shown) continue;
        const ScrambleMotion::Place p = motion.place(shot, t);
        glow(p.x + 0.5, p.y + 1.0, 5.0f, {255.0f, 240.0f, 170.0f}, 0.45f);
        for (int i = 0; i < 5; ++i) glow(p.x - 2.2 * i, p.y + 1.0, 8.0f - float(i), {255.0f, 190.0f, 80.0f}, 0.22f - 0.04f * float(i));
    }
    for (size_t i = 0; i < motion.slots().size(); ++i) {
        const ScrambleMotion::Slot& slot = motion.slots()[i];
        const ScrambleMotion::Place p = motion.place(slot, t);
        const double x = p.x + kSide / 2.0, y = p.y + kSide / 2.0;
        // Flames are never still.
        const float flicker = 1.0f + 0.14f * std::sin(0.55f * time + 1.7f * float(i)) + 0.08f * std::sin(1.3f * time + 2.9f * float(i));
        switch (slot.what) {
        case Thing::Ship: // its engine, at the back of the second drawing
            if (slot.now.code & 1) {
                const double length = motion.flame(t); // its light goes with it
                const float size = float(0.4 + 0.6 * length);
                glow(p.x + ScrambleMotion::kNozzle - 8.0 * length, y, 9.0f * size * flicker, {255.0f, 200.0f, 110.0f}, 0.42f);
                glow(p.x + ScrambleMotion::kNozzle - 12.0 * length, y, 18.0f * size, {255.0f, 110.0f, 40.0f}, 0.25f * flicker);
            }
            break;
        case Thing::Bomb: glow(x, y, 11.0f, {255.0f, 150.0f, 60.0f}, 0.28f * flicker); break;
        case Thing::Rocket: // it goes up on its fire
            glow(x, p.y + 15.0, 7.0f * flicker, {255.0f, 220.0f, 130.0f}, 0.45f);
            glow(x, p.y + 18.0, 15.0f, {255.0f, 110.0f, 40.0f}, 0.27f * flicker);
            break;
        case Thing::Saucer: glow(x, y, 16.0f, {120.0f, 190.0f, 255.0f}, 0.26f + 0.08f * std::sin(0.25f * time + float(i))); break;
        case Thing::Meteor: // with a tail of fire
            glow(x, y, 17.0f, {255.0f, 150.0f, 60.0f}, 0.4f * flicker);
            for (int j = 1; j < 6; ++j) glow(x + 7.0 * j, y, 13.0f - 1.6f * float(j), {255.0f, 100.0f, 30.0f}, (0.34f - 0.055f * float(j)) * flicker);
            break;
        case Thing::Blast: glow(x, y, 20.0f, {255.0f, 170.0f, 70.0f}, 0.25f * flicker); break; // the game's
        default: break;
        }
    }
}

std::vector<BezelMirror::Flame> ScrambleFx::flames(const ScrambleMotion& motion, double t) {
    using Thing = ScrambleMotion::Thing;
    std::vector<BezelMirror::Flame> out;
    const float time = float(std::fmod(t, 6283.0));
    for (size_t i = 0; i < motion.slots().size(); ++i) {
        const ScrambleMotion::Slot& slot = motion.slots()[i];
        const ScrambleMotion::Place p = motion.place(slot, t);
        const float y = float(p.y) + kSide / 2.0f, flicker = 1.0f + 0.12f * std::sin(0.55f * time + 1.7f * float(i));
        const auto fire = [&](float x, float at, float size, float much) { out.push_back({x, at, size, {much * flicker, 0.34f * much * flicker, 0.06f * much}}); };
        if (slot.what == Thing::Ship && (slot.now.code & 1)) {
            const float length = float(motion.flame(t));
            fire(float(p.x + ScrambleMotion::kNozzle) - 6.0f * length, y, 2.2f + 1.6f * length, 0.5f + 0.5f * length);
        } else if (slot.what == Thing::Rocket) fire(float(p.x) + kSide / 2.0f, float(p.y) + 15.0f, 3.2f, 0.7f);
        else if (slot.what == Thing::Meteor) fire(float(p.x) + kSide / 2.0f + 5.0f, y, 5.0f, 0.8f);
    }
    return out;
}

void ScrambleFx::draw(const ScrambleMotion& motion, double t, int k, std::vector<uint32_t>& out) const {
    SpillCanvas c{out, kW * k, kH * k};
    if (lights) draw_lights(motion, t, c, float(k));
    draw_explosions(c, motion.ground(t), t, float(k));
}

bool ScrambleFx::spill(const ScrambleMotion& motion, double t, int k, std::vector<uint32_t>& out, SpillBox& box) const {
    if (!active()) {
        box = {};
        return false;
    }
    return draw_spilt(kW * k, kH * k, k, out, box, [&](SpillCanvas& c) { draw_explosions(c, motion.ground(t), t, float(k)); });
}

void ScrambleFx::draw_explosions(SpillCanvas& c, double ground, double t, float s) const {
    if (burning_) { // the ship's wreck: flames that rise, lower and lower
        const float age = std::max(0.0f, float(t - fire_since_) + 1.0f), high = 1.0f - 0.55f * std::min(1.0f, age / kBurnFrames);
        const float x = float(fire_x_ - ground) * s, y = (fire_y_ + 4.0f) * s;
        c.light(x, y, 40.0f * high * s, 255.0f, 130.0f, 40.0f, 0.4f * (1.0f + 0.12f * std::sin(0.8f * age)));
        for (int layer = 0; layer < 3; ++layer) {
            const Rgb own = layer == 0 ? Rgb{225.0f, 60.0f, 20.0f} : layer == 1 ? Rgb{255.0f, 150.0f, 40.0f} : Rgb{255.0f, 240.0f, 170.0f};
            const float inner = 1.0f - 0.3f * float(layer);
            for (int i = 0; i < 11; ++i) { // each flame rises, thins out and begins again
                const float life = 17.0f + float(i * 5 % 7), u = std::fmod(age + float(i) * 6.3f, life) / life;
                const float side = (float(i) - 5.0f) * 2.2f * (1.0f - 0.55f * u) + 0.8f * std::sin(0.35f * age + 2.0f * float(i));
                ball(c, x + side * high * inner * s, y - 21.0f * u * high * inner * s, 5.0f * (1.0f - 0.85f * u) * high * inner * s, own, 0.92f);
            }
        }
    }
    for (const Blast& b : blasts_) {
        const float age = float(t - b.born) + 1.0f;
        if (age < 0.0f) continue;
        const float x = float(b.x - ground) * s, y = b.y * s, size = std::sqrt(b.scale);
        const Rgb own = rgb(b.colour);
        const float flash = 1.0f - age / (kFlashFrames * std::max(0.7f, size));
        if (flash > 0.0f) {
            const float r = (7.0f + 6.0f * (1.0f - flash)) * size * s;
            c.light(x, y, r * 3.2f, own.r, own.g, own.b, 0.55f * flash);
            ball(c, x, y, r * (0.5f + 0.5f * flash), mix(own, {255.0f, 252.0f, 235.0f}, flash), flash);
        }
        const float lasts = kBallFrames * std::min(1.4f, size);
        if (b.fire && age < lasts) {
            const float left = std::min(1.0f, (lasts - age) / (0.6f * lasts)), u = age / lasts, big = 0.55f * size;
            for (int i = 0; i < 9; ++i) {
                const float a = kTurn * float(i) / 9.0f + 0.12f * age, r = (9.0f + 11.0f * u + 3.0f * std::sin(0.9f * age + 2.4f * float(i))) * big * s;
                ball(c, x + std::cos(a) * r, y + std::sin(a) * r - 7.0f * u * big * s, 12.0f * (1.0f - 0.4f * u) * big * s,
                     {255.0f, 120.0f + 60.0f * std::sin(0.7f * age + float(i)), 30.0f}, 0.85f * left);
            }
            ball(c, x, y, 16.0f * (1.0f - 0.5f * u) * big * s, {255.0f, 205.0f, 80.0f}, left);
            ball(c, x, y, 9.0f * (1.0f - 0.6f * u) * big * s, {255.0f, 250.0f, 225.0f}, left);
        }
        if (b.scale < 0.5f) continue; // no shock wave for a bomb on the ground
        const float u = age / (kRingFrames * size);
        if (u < 1.0f)
            ring(c, x, y, 26.0f * size * s * (1.0f - (1.0f - u) * (1.0f - u)), (0.9f + 1.6f * (1.0f - u)) * s, mix(own, {255.0f, 245.0f, 220.0f}, 0.5f),
                 (1.0f - u) * (1.0f - u) * 0.8f);
    }
    for (const Piece& p : pieces_) {
        const float age = float(t - p.born) + 1.0f;
        if (age < 0.0f || age > p.life) continue;
        const float left = 1.0f - age / p.life, x = float(p.x - ground);
        for (int i = 6; i >= 0; --i) { // the trail, then the piece
            const float a = age - 1.4f * float(i);
            if (a < 0.0f) continue;
            const float gone = thrown(a, kPieceDrag);
            const Rgb fire = i ? mix({255.0f, 170.0f, 60.0f}, {190.0f, 40.0f, 20.0f}, float(i) / 6.0f) : Rgb{255.0f, 235.0f, 170.0f};
            // They fall back.
            ball(c, (x + p.vx * gone) * s, (p.y + p.vy * gone + 0.014f * a * a) * s, (2.0f - 0.2f * float(i)) * s * (0.4f + 0.6f * left), fire,
                 (i ? 0.55f : 1.0f) * std::min(1.0f, 2.0f * left));
        }
    }
    for (const Spark& p : sparks_) {
        const float age = float(t - p.born) + 1.0f;
        if (age < 0.0f || age > p.life) continue;
        const float left = 1.0f - age / p.life, gone = thrown(age, kSparkDrag);
        ball(c, (float(p.x - ground) + p.vx * gone) * s, (p.y + p.vy * gone) * s, p.size * s * (0.4f + 0.6f * left),
             mix(rgb(p.colour), {255.0f, 250.0f, 230.0f}, left * left * 0.6f), std::min(1.0f, 1.8f * left));
    }
}

} // namespace ae
