#include "core/frogger_fx.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace ae {

using namespace blast_paint;

namespace {

constexpr float kTurn = 6.2831853f;
constexpr int kW = Frogger::kScreenWidth, kH = Frogger::kScreenHeight, kSide = Frogger::kSpriteSize, kLong = Frogger::kRowLength;
constexpr int kTile = 8;
constexpr float kDrag = 0.055f;
constexpr int kRoad = 18, kRoadEnd = 28;   // its rows of tiles
constexpr int kRiverTop = 24;              // pixels: under the scores
constexpr float kBayY = 40.0f;             // the middle of the bays
constexpr uint8_t kNothing = 0x10;         // the blank tile

// A heart, 7 x 6.
constexpr std::array<uint8_t, 6> kHeart = {0b0110110, 0b1111111, 0b1111111, 0b0111110, 0b0011100, 0b0001000};

} // namespace

void FroggerFx::reset() {
    bits_.clear();
    waves_.clear();
    cars_.clear();
    valid_ = false;
}

float FroggerFx::random(float from, float to) {
    seed_ = seed_ * 1664525u + 1013904223u;
    return from + (to - from) * float(seed_ >> 8) / float(1 << 24);
}

void FroggerFx::splash(float x, float y, double born) {
    ++splashes_;
    waves_.push_back({x, y, 11.0f, 0.0f, 0xC8E8FF, born, 9.0f, true});
    for (int i = 0; i < 4; ++i) waves_.push_back({x, y, 17.0f + 5.0f * float(i), 1.3f, i ? 0x7FB4F0u : 0xD8F0FFu, born + 9.0 * i, 34.0f, false});
    constexpr uint32_t kDrops[3] = {0xE8F8FF, 0x9CD0FF, 0x4C90E8};
    for (int i = 0; i < 46; ++i) { // up, then back in the river
        const float a = kTurn * (float(i) + random(-0.4f, 0.4f)) / 46.0f, speed = random(0.25f, 1.25f);
        bits_.push_back({Shape::Drop, x + 3.0f * std::cos(a), y + 2.0f * std::sin(a), std::cos(a) * speed, std::sin(a) * speed * 0.6f - random(0.7f, 2.0f), 0.055f,
                         kDrops[i % 3], born, random(24.0f, 44.0f), random(0.7f, 1.7f)});
    }
}

// Its own dots fly apart, each from where it was.
void FroggerFx::crush(const Frogger& s, const Frogger::Sprite& frog, float x, float y, double born) {
    ++crushed_;
    waves_.push_back({x, y, 15.0f, 0.0f, 0xFFF0B0, born, 9.0f, true});
    waves_.push_back({x, y, 24.0f, 1.5f, 0xFFE070, born, 20.0f, false});
    for (int j = 0; j < kSide; ++j)
        for (int i = 0; i < kSide; ++i) {
            const uint8_t dot = s.sprite_dot(frog, i, j);
            if (!dot) continue;
            const float dx = float(i) + 0.5f - kSide / 2.0f, dy = float(j) + 0.5f - kSide / 2.0f;
            const float a = std::atan2(dy, dx) + random(-0.4f, 0.4f), speed = random(0.3f, 2.1f);
            bits_.push_back({Shape::Spark, x + dx, y + dy, std::cos(a) * speed, std::sin(a) * speed, 0.0f, s.colour(frog.colour, dot), born, random(16.0f, 34.0f), random(0.7f, 1.4f)});
        }
    for (int i = 0; i < 7; ++i) { // and it sees stars
        const float a = kTurn * float(i) / 7.0f;
        bits_.push_back({Shape::Star, x, y, std::cos(a) * 1.5f, std::sin(a) * 1.5f, 0.0f, i % 2 ? 0xFFE040u : 0xFFFFFFu, born, 34.0f, 2.6f});
    }
}

void FroggerFx::greet(float x, float y, const Frogger::Events& what, double born) {
    ++greeted_;
    waves_.push_back({x, y, 18.0f, 0.0f, 0xFFE890, born, 14.0f, true});
    waves_.push_back({x, y, 27.0f, 1.4f, 0xFFD860, born, 26.0f, false});
    const auto shower = [&](int many, uint32_t one, uint32_t two, float fast) {
        for (int i = 0; i < many; ++i) {
            const float a = kTurn * (float(i) + random(-0.4f, 0.4f)) / float(many), speed = random(0.4f, 1.6f) * fast;
            bits_.push_back({i % 3 ? Shape::Spark : Shape::Star, x, y, std::cos(a) * speed, std::sin(a) * speed, 0.02f, i % 2 ? one : two, born, random(30.0f, 56.0f),
                             i % 3 ? random(0.8f, 1.4f) : random(1.8f, 3.0f)});
        }
    };
    shower(34, 0xFFD23C, 0xFFF6C0, 1.0f);
    if (what.flies) shower(24, 0x58F078, 0xC8FFD0, 1.4f);
    if (what.ladies)
        for (int i = 0; i < 9; ++i)
            bits_.push_back({Shape::Heart, x + 3.0f * float(i - 4), y, 0.14f * float(i - 4), -random(0.5f, 1.3f), 0.0f, i % 2 ? 0xFF6CA8u : 0xFF3060u, born + 4.0 * (i % 3), random(50.0f, 80.0f),
                             random(0.8f, 1.3f)});
}

void FroggerFx::firework(double born) {
    constexpr uint32_t kColours[6] = {0xFF5050, 0xFFD23C, 0x58F078, 0x5CC8FF, 0xFF6CE0, 0xFFFFFF};
    const uint32_t colour = kColours[size_t(random(0.0f, 5.99f))];
    const float x = random(30.0f, float(kW) - 30.0f), y = random(50.0f, 150.0f), big = random(0.8f, 1.3f);
    waves_.push_back({x, y, 16.0f * big, 0.0f, colour, born, 10.0f, true});
    for (int i = 0; i < 48; ++i) {
        const float a = kTurn * float(i) / 24.0f, speed = (i < 24 ? 2.0f : 1.15f) * big * random(0.9f, 1.1f);
        bits_.push_back({Shape::Spark, x, y, std::cos(a) * speed, std::sin(a) * speed, 0.018f, i % 5 ? colour : 0xFFFFFFu, born, random(44.0f, 70.0f), random(1.3f, 2.1f)});
    }
}

// What is on the road: tiles side by side.
void FroggerFx::find_cars(const Frogger& s) {
    cars_.clear();
    if (!FroggerScene::shows(s)) return; // words
    constexpr int kColumns = kLong / kTile;
    for (int row = kRoad; row < kRoadEnd; row += 2) {
        const auto there = [&](int c) { return s.shown_tile(row, (c + kColumns) % kColumns) != kNothing || s.shown_tile(row + 1, (c + kColumns) % kColumns) != kNothing; };
        for (int c = 0; c < kColumns; ++c) {
            if (!there(c) || there(c - 1)) continue;
            int end = c + 1;
            while (end - c < kColumns && there(end)) ++end;
            if (end - c <= 6) cars_.push_back({row, c * kTile, end * kTile}); // longer: a text
        }
    }
}

void FroggerFx::update(const Frogger& s, const FroggerMotion& motion) {
    const uint64_t f = s.frame_count();
    const bool follows = valid_ && f == frame_ + 1;
    if (!follows) reset(); // a state, a rewind
    valid_ = true;
    frame_ = f;
    const double now = double(f);
    std::erase_if(bits_, [&](const Bit& b) { return now - b.born > b.life + 1.0; });
    std::erase_if(waves_, [&](const Wave& w) { return now - w.born > w.life + 1.0; });
    find_cars(s);
    const FroggerMotion::Slot& slot = motion.slots()[size_t(Frogger::kFrogSlot)];
    const uint8_t code = slot.now.shown ? slot.now.code : uint8_t(0), was = code_;
    code_ = code;
    const Frogger::Events& ev = s.events();
    if (explosions && follows) {
        const float x = float(slot.x) + kSide / 2.0f, y = float(slot.y) + kSide / 2.0f;
        if (Frogger::is_drowning(code) && !Frogger::is_drowning(was)) splash(x, y, now);
        if (Frogger::is_crushed(code) && !Frogger::is_crushed(was)) crush(s, frog_, x, y, now);
        if (ev.homes) greet(Frogger::bay_x(ev.bay), kBayY, ev, now);
        if (ev.level)
            for (int i = 0; i < 10; ++i) firework(now + 11.0 * i);
    }
    if (Frogger::is_frog(code)) frog_ = slot.now;
}

// The river glitters: small waves, only where the water shows.
void FroggerFx::draw_water(double t, int k, std::vector<uint32_t>& out) const {
    const int w = kW * k;
    const float time = float(std::fmod(t, 36000.0));
    std::vector<float> crest(size_t(w), 0.0f); // of the wave that is drawn, one every two pixels
    int wave = -1;
    for (int y = kRiverTop * k; y < Frogger::kRiver * k; ++y) {
        const float v = (float(y) + 0.5f) / float(2 * k);
        if (int(v) != wave) {
            wave = int(v);
            const float own = float(wave), phase = own * 2.4f, slow = 0.011f + 0.004f * std::sin(own * 1.7f);
            for (int x = 0; x < w; ++x) {
                const float u = (float(x) + 0.5f) / float(k);
                crest[size_t(x)] = std::sin(u * 0.13f + phase + time * slow * 2.0f) + std::sin(u * 0.071f - phase * 1.9f - time * slow * 3.0f) - 1.15f;
            }
        }
        const float thick = 1.0f - std::abs(2.0f * (v - float(wave)) - 1.0f);
        uint32_t* line = &out[size_t(y) * size_t(w)];
        for (int x = 0; x < w; ++x) {
            if (line[x] != Frogger::kWater || crest[size_t(x)] <= 0.0f) continue;
            const Rgb q = mix(rgb(Frogger::kWater), {90.0f, 150.0f, 235.0f}, std::min(0.75f, crest[size_t(x)] * thick * 1.1f));
            line[x] = clip(q.r) << 16 | clip(q.g) << 8 | clip(q.b);
        }
    }
}

void FroggerFx::draw_lamps(const FroggerMotion& motion, double t, int k, std::vector<uint32_t>& out) const {
    const int long_ = kBeamLong * k, high = kBeamHigh * k, w = kW * k;
    if (beam_k_ != k) { // two lamps, whose light widens and goes out
        beam_k_ = k;
        std::vector<uint32_t> grey(size_t(long_) * size_t(high), 0);
        SpillCanvas c{grey, long_, high};
        for (const float side : {4.5f, 11.5f})
            for (int i = 0; i < 12; ++i) {
                const float far = 1.0f + 2.1f * float(i);
                c.light(far * float(k), (kBeamHigh / 2 - 8 + side) * float(k), (3.6f + 0.55f * float(i)) * float(k), 255.0f, 255.0f, 255.0f, 0.22f - 0.016f * float(i));
            }
        beam_.resize(grey.size());
        for (size_t i = 0; i < grey.size(); ++i) beam_[i] = uint8_t(grey[i]);
    }
    SpillCanvas c{out, w, kH * k};
    for (const Car& car : cars_) {
        const double speed = motion.speed(car.row);
        if (speed == 0.0) continue;
        const bool right = speed > 0.0;
        const double shift = motion.shift(car.row, t) - (kLong - kW) / 2, size = car.to - car.from;
        const double left = std::fmod(car.from + shift + 2.0 * kLong + size, double(kLong)) - size;
        const int front = int(std::lround((right ? left + size : left) * k)), top = (car.row * kTile + 8 - kBeamHigh / 2) * k;
        for (int j = 0; j < high; ++j) {
            uint32_t* line = &out[size_t(top + j) * size_t(w)];
            const uint8_t* beam = &beam_[size_t(j) * size_t(long_)];
            for (int i = 0; i < long_; ++i) {
                const int x = right ? front + i : front - 1 - i, much = beam[i];
                if (!much || x < 0 || x >= w) continue;
                const uint32_t p = line[x];
                const auto lit = [&](int at, int own) { // the ground's own colour, and the haze
                    const int v = int(p >> at & 255);
                    return uint32_t(std::min(255, v + ((textured ? v * 7 / 4 + own / 5 : own) * much >> 8))) << at;
                };
                line[x] = lit(16, 255) | lit(8, 236) | lit(0, 170);
            }
        }
        const float back = float(right ? left + 0.5 : left + size - 0.5) * float(k);
        for (const float side : {4.5f, 11.5f}) c.light(back, (float(car.row * kTile) + side) * float(k), 4.5f * float(k), 255.0f, 30.0f, 20.0f, 0.5f);
    }
}

void FroggerFx::draw_bursts(SpillCanvas& c, double t, float s) const {
    for (const Wave& w : waves_) {
        const float age = float(t - w.born) + 1.0f, u = age / w.life;
        if (age < 0.0f || u >= 1.0f) continue;
        const Rgb own = rgb(w.colour);
        const float left = 1.0f - u;
        if (w.flash) {
            c.light(w.x * s, w.y * s, w.reach * 2.4f * s, own.r, own.g, own.b, 0.55f * left);
            ball(c, w.x * s, w.y * s, w.reach * (0.35f + 0.65f * std::sqrt(u)) * s, mix(own, {255.0f, 255.0f, 255.0f}, left), left * left * 0.9f);
        } else {
            ring(c, w.x * s, w.y * s, w.reach * (1.0f - left * left) * s, (w.wide * (0.6f + left)) * s, own, left * 0.8f);
        }
    }
    for (const Bit& b : bits_) {
        const float age = float(t - b.born) + 1.0f;
        if (age < 0.0f || age > b.life) continue;
        const float left = 1.0f - age / b.life, gone = b.shape == Shape::Drop ? age : thrown(age, b.shape == Shape::Heart ? 0.02f : kDrag);
        const float x = (b.x + b.vx * gone) * s, y = (b.y + b.vy * gone + 0.5f * b.fall * age * age) * s, strong = std::min(1.0f, 2.2f * left);
        const Rgb own = rgb(b.colour);
        switch (b.shape) {
        case Shape::Spark:
            ball(c, x, y, b.size * s * (0.4f + 0.6f * left), mix(own, {255.0f, 255.0f, 240.0f}, left * left * 0.5f), strong);
            break;
        case Shape::Drop: ball(c, x, y, b.size * s * (0.5f + 0.5f * left), own, strong); break;
        case Shape::Star: { // four points, twinkling
            const float r = b.size * s * (0.35f + 0.65f * left) * (0.8f + 0.2f * std::sin(0.7f * age + b.vx * 9.0f));
            int x0, y0, x1, y1;
            if (!c.cut(x, y, r, x0, y0, x1, y1)) break;
            for (int j = y0; j <= y1; ++j)
                for (int i = x0; i <= x1; ++i) {
                    const float dx = std::abs(float(i) + 0.5f - x) / r, dy = std::abs(float(j) + 0.5f - y) / r;
                    const float q = 1.0f - std::sqrt(dx) - std::sqrt(dy);
                    if (q > 0.0f) cover(c, i, j, mix(own, {255.0f, 255.0f, 255.0f}, std::min(1.0f, q * 1.5f)), std::min(1.0f, 4.0f * q) * strong);
                }
            break;
        }
        case Shape::Heart: { // it sways as it rises
            const float side = b.size * s, cx = x + 1.8f * std::sin(0.12f * age + b.x) * s;
            int x0 = int(std::floor(cx - 3.5f * side)), y0 = int(std::floor(y - 3.0f * side)), x1 = int(std::ceil(cx + 3.5f * side)), y1 = int(std::ceil(y + 3.0f * side));
            const float left0 = cx - 3.5f * side, top0 = y - 3.0f * side;
            if (!c.cut(x0, y0, x1, y1)) break;
            for (int j = y0; j <= y1; ++j)
                for (int i = x0; i <= x1; ++i) {
                    const int u = int(std::floor((float(i) + 0.5f - left0) / side)), v = int(std::floor((float(j) + 0.5f - top0) / side));
                    if (u >= 0 && u < 7 && v >= 0 && v < 6 && (kHeart[size_t(v)] >> (6 - u) & 1)) cover(c, i, j, own, strong);
                }
            break;
        }
        }
    }
}

void FroggerFx::draw(const FroggerMotion& motion, double t, int k, std::vector<uint32_t>& out) const {
    SpillCanvas c{out, kW * k, kH * k};
    if (lights) {
        if (!textured) draw_water(t, k, out);
        draw_lamps(motion, t, k, out);
    }
    draw_bursts(c, t, float(k));
}

bool FroggerFx::spill(double t, int k, std::vector<uint32_t>& out, SpillBox& box) const {
    if (!active()) {
        box = {};
        return false;
    }
    return draw_spilt(kW * k, kH * k, k, out, box, [&](SpillCanvas& c) { draw_bursts(c, t, float(k)); });
}

} // namespace ae
