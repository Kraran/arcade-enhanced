#include "core/dkong_bezel.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace ae {

namespace {

using B = DonkeyKongBezel;
constexpr B::Kind Flame = B::Flame, Barrel = B::Barrel, Hammer = B::Hammer, Heart = B::Heart, Load = B::Load, Toy = B::Toy, Kong = B::Kong, Mario = B::Mario,
                  Pauline = B::Pauline, Fire = B::Fire, BlueFire = B::BlueFire;
constexpr B::Piece kPieces[] = {
#include "core/dkong_bezel_pieces.h"
};

constexpr double kTurn = 2.0 * std::numbers::pi, kNever = -1.0e6;
constexpr float kW = float(DonkeyKong::kScreenWidth), kH = float(DonkeyKong::kScreenHeight);
constexpr uint16_t kChestCount = 0x6390, kChestOn = 0x6391;
constexpr float kAlarmFrames = 130.0f, kLowFrames = 420.0f, kWonFrames = 230.0f;

// Exact however long the game lasts.
float wave(double t, double frames, double ahead) { return float(std::sin((std::fmod(t / frames, 1.0) + ahead) * kTurn)); }

float chance(uint32_t a, uint32_t b) {
    uint32_t v = a * 0x9E3779B1u ^ (b + 0x7F4A7C15u) * 0x85EBCA6Bu;
    v = (v ^ v >> 15) * 0xC2B2AE35u;
    return float((v ^ v >> 13) >> 8) / float(1 << 24);
}

// Up and down again, then a small second time: 0 to 1.
float hop(float age, float lasts) {
    if (age <= 0.0f) return 0.0f;
    if (const float u = age / lasts; u < 1.0f) return 4.0f * u * (1.0f - u);
    const float u = (age - lasts) / (lasts * 0.55f);
    return u < 1.0f ? 0.3f * 4.0f * u * (1.0f - u) : 0.0f;
}

// Two knocks, as a heart does: 0 to 1.
float beat(double t, double every, double ahead) {
    const double at = t / every + ahead;
    const float age = float((at - std::floor(at)) * every);
    const auto knock = [&](float from) { return age < from ? 0.0f : std::exp(-(age - from) * 0.24f) * std::min(1.0f, (age - from) / 2.5f); };
    return knock(0.0f) + 0.7f * knock(11.0f);
}

// In game pixels: a place of the bezel.
float game_x(float x) { return (x - B::kGameX) * kW / B::kGameWide; }
float game_y(float y) { return (y - B::kGameY) * kH / B::kGameHigh; }

// Which way is up for a piece: those on the sides of the striped frame lie down.
std::array<float, 2> up_of(const B::Piece& p) {
    const float x = float(p.x) + float(p.w) / 2.0f;
    if (x > 2150.0f && x < 2850.0f) return {1.0f, 0.0f};
    if (x > 5150.0f && x < 5850.0f) return {-1.0f, 0.0f};
    return {0.0f, -1.0f};
}

} // namespace

std::span<const B::Piece> DonkeyKongBezel::pieces() { return kPieces; }

void DonkeyKongBezel::reset() {
    shocks_.clear();
    thumps_.clear();
    jumps_.clear();
    dead_ = last_dead_ = won_ = hurry_ = held_ = dropped_ = kNever;
    holds_ = jumping_ = valid_ = false;
    count_ = 0;
}

void DonkeyKongBezel::update(const DonkeyKong& dk) {
    const uint64_t f = dk.frame_count();
    if (valid_ && f != frame_ + 1) reset(); // a state, a rewind
    const double now = double(f);
    const DonkeyKongEvents& e = dk.events();
    if (e.kong_lands) shocks_.add(now, 0.7f);
    if (e.kong_falls) shocks_.add(now, 1.6f);
    if (e.smash) shocks_.add(now, 0.3f);
    if (e.death) dead_ = now;
    if (e.last_life) last_dead_ = now;
    if (e.stage_won || e.extra_life) won_ = now;
    if (e.hurry) hurry_ = now;

    const bool holds = dk.hammer_left() > 0.0;
    if (holds && !holds_) held_ = now;
    if (!holds && holds_) dropped_ = now;
    holds_ = holds;

    const int count = dk.peek(kChestOn) ? dk.peek(kChestCount) : 0;
    if (valid_ && count != count_ && (count == 0x20 || count == 0x40 || count == 0x60)) thumps_.add(now, count == 0x40 ? -1.0f : 1.0f);
    count_ = count;

    const DonkeyKong::SpriteList list = dk.sprite_list();
    const uint8_t* him = &list[size_t(DonkeyKongMario::kSlot) * 4];
    const bool jumping = him[0] && (him[1] & 0x7F) == 0x0E;
    if (valid_ && jumping && !jumping_) jumps_.add(now, 1.0f);
    jumping_ = jumping;

    frame_ = f;
    valid_ = true;
}

float DonkeyKongBezel::blue(double t) const {
    const float in = std::clamp((float(t - held_) + 1.0f) / 12.0f, 0.0f, 1.0f);
    return holds_ ? in : in * std::clamp(1.0f - (float(t - dropped_) + 1.0f) / 20.0f, 0.0f, 1.0f);
}

float DonkeyKongBezel::power(double t) const {
    const float age = float(t - last_dead_) + 1.0f;
    if (age < 0.0f || age > kLowFrames) return 1.0f;
    return 1.0f - 0.65f * std::min(std::clamp((age - 60.0f) / 80.0f, 0.0f, 1.0f), std::clamp((kLowFrames - age) / 100.0f, 0.0f, 1.0f));
}

float DonkeyKongBezel::flare(double t) const {
    float much = 0.0f;
    for (const Shock& s : shocks_.all)
        if (const float age = float(t - s.at) + 1.0f; age > 0.0f && age < 90.0f) much += std::min(1.0f, 1.3f * s.strength) * std::min(1.0f, age / 6.0f) * std::exp(-age / 22.0f);
    return std::min(1.0f, much);
}

DonkeyKongBezel::Shake DonkeyKongBezel::shake(double t) const {
    Shake out;
    for (const Shock& s : shocks_.all) {
        const float age = float(t - s.at) + 1.0f;
        if (s.strength < 0.5f || age <= 0.0f || age > 70.0f) continue;
        const float much = 15.0f * s.strength * std::exp(-age / 13.0f);
        out.y += much * std::sin(age * 0.95f);
        out.x += 0.35f * much * std::sin(age * 0.71f + 1.0f);
    }
    return out;
}

DonkeyKongBezel::Pose DonkeyKongBezel::pose(size_t i, double t) const {
    const Piece& p = kPieces[i];
    const uint32_t id = uint32_t(i) + 1;
    const double ahead = double(chance(id, 1));
    const float x = float(p.x) + float(p.w) / 2.0f, y = float(p.y) + float(p.h) / 2.0f;
    Pose out;
    float high = 0.0f; // off the ground, in units

    // The shocks reach it later the further it is.
    const float late = std::hypot(x - kWidth / 2.0f, y - kHeight / 2.0f) / 380.0f;
    float swing = 0.0f;
    for (const Shock& s : shocks_.all) {
        const float age = float(t - s.at) + 1.0f - late;
        if (age <= 0.0f || age > 500.0f) continue;
        const float own = s.strength * (0.7f + 0.6f * chance(id, 2));
        high += 46.0f * own * hop(age, 15.0f + 9.0f * std::sqrt(own));
        const float side = chance(id, 3) < 0.5f ? -1.0f : 1.0f;
        out.angle += side * 0.09f * own * std::exp(-age / 16.0f) * std::sin(age * 0.33f);
        swing += side * 0.075f * own * std::exp(-age / 110.0f) * std::sin(age / 17.0f);
    }

    const float held = blue(t);
    const float won_age = float(t - won_) + 1.0f, won = won_age > 0.0f && won_age < kWonFrames ? std::min(1.0f, (kWonFrames - won_age) / 40.0f) : 0.0f;
    switch (p.kind) {
    case Flame: return {};
    case Barrel: { // now and then it rocks, as if about to go
        const double at = t / (260.0 + 160.0 * ahead) + ahead;
        const float u = float(at - std::floor(at));
        if (u < 0.45f) out.angle += 0.045f * std::sin(u / 0.45f * float(kTurn) * 2.0f) * std::sin(u / 0.45f * float(kTurn) / 2.0f);
        break;
    }
    case Hammer: { // it strikes to the left, as drawn, at the pace of the game's
        const double at = t / 32.0 + ahead;
        const float u = float(at - std::floor(at)), down = u < 0.62f ? 0.5f - 0.5f * std::cos(u / 0.62f * float(kTurn) / 2.0f) : 1.0f - (u - 0.62f) / 0.38f;
        out.angle += 0.03f * wave(t, 210.0, ahead) * (1.0f - held) + held * (0.42f * down - 0.30f);
        break;
    }
    case Heart:
        out.grow = 1.0f + (0.06f + 0.26f * won) * beat(t, won > 0.0f ? 44.0 : 84.0, won > 0.0f ? 0.0 : ahead);
        break;
    case Load: // it hangs: no hop
        return {0.0f, 0.0f, 0.020f * wave(t, 230.0 + 60.0 * ahead, ahead) + swing, 1.0f};
    case Toy: out.angle += 0.022f * wave(t, 250.0 + 70.0 * ahead, ahead); break;
    case Kong:
        out.grow = 1.0f + 0.010f * wave(t, 150.0 + 40.0 * ahead, ahead);
        for (const Shock& s : thumps_.all)
            if (const float age = float(t - s.at) + 1.0f; age > 0.0f && age < 60.0f) {
                high += 26.0f * hop(age, 13.0f);
                out.angle += s.strength * 0.07f * std::exp(-age / 9.0f) * std::sin(std::min(age * 0.35f, 3.14f));
            }
        break;
    case Mario: {
        for (const Shock& s : jumps_.all)
            if (const float age = float(t - s.at) + 1.0f; age > 0.0f && age < 60.0f) high += 44.0f * hop(age, 26.0f);
        out.angle += 0.014f * wave(t, 170.0, ahead);
        if (held > 0.0f && y > 2850.0f) { // the one with a hammer strikes too
            const double at = t / 32.0;
            const float u = float(at - std::floor(at));
            out.angle += held * 0.07f * std::sin(u * float(kTurn));
            high += held * 12.0f * hop(u * 32.0f, 16.0f);
        }
        if (const float age = float(t - dead_) + 1.0f; age > 0.0f && age < kAlarmFrames)
            out.angle += 0.16f * std::sin(age * 0.24f) * std::exp(-age / 45.0f);
        break;
    }
    case Pauline:
        out.angle += 0.022f * wave(t, 130.0, ahead);
        if (won > 0.0f) high += won * 24.0f * hop(std::fmod(won_age, 30.0f), 18.0f);
        break;
    case Fire:
    case BlueFire:
        high += 7.0f * (0.5f + 0.5f * wave(t, 46.0, 0.0));
        out.angle += 0.03f * wave(t, 74.0, 0.2) + held * 0.035f * wave(t, 9.0, 0.0); // afraid
        break;
    }
    const auto up = up_of(p);
    out.dx = up[0] * high;
    out.dy = up[1] * high;
    return out;
}

float DonkeyKongBezel::lean(size_t i, float up, double t) const {
    const double ahead = double(chance(uint32_t(i) + 1, 1)), v = double(up);
    const float much = kPieces[i].kind == Flame ? 1.0f : 0.45f;
    // Waves that climb.
    return much * up * (13.0f * wave(t, 41.0, ahead - 0.55 * v) + 7.0f * wave(t, 23.0, 2.0 * ahead - 0.9 * v) + 9.0f * wave(t, 113.0, 3.0 * ahead));
}

float DonkeyKongBezel::taller(size_t i, double t) const {
    const double ahead = double(chance(uint32_t(i) + 1, 1));
    const float own = 1.0f + 0.09f * wave(t, 31.0, ahead) + 0.05f * wave(t, 17.0, 2.0 * ahead) + 0.05f * wave(t, 139.0, 3.0 * ahead);
    return (own + 0.45f * flare(t)) * (0.40f + 0.60f * power(t));
}

DonkeyKongBezel::Ember DonkeyKongBezel::ember(size_t i, int n, double t) const {
    const Piece& p = kPieces[i];
    const uint32_t id = uint32_t(i) * 16 + uint32_t(n) + 1;
    const double lasts = 70.0 + 50.0 * double(chance(id, 1)), at = t / lasts + double(chance(id, 2)), turn = std::floor(at);
    const float u = float(at - turn), r = chance(id, uint32_t(int64_t(turn)) + 3), q = chance(id, uint32_t(int64_t(turn)) + 7777);
    const float way = (r - 0.5f) * 150.0f, sway = 14.0f * std::sin(u * 9.0f + r * 6.0f);
    return {float(p.px) + (q - 0.5f) * 70.0f + way * u + sway * u, float(p.py) - 110.0f - (170.0f + 120.0f * q) * u, 9.0f * (1.0f - 0.5f * u),
            std::min(1.0f, u * 8.0f) * (1.0f - u) * power(t)};
}

std::vector<BezelLamp> DonkeyKongBezel::lamps(const DonkeyKongMotion& motion, const DonkeyKongFx& fx, double t) const {
    std::vector<BezelLamp> out;
    const auto scaled = [](Rgb c, float much) {
        for (float& v : c) v *= much;
        return c;
    };
    // The game's own: the nearer an edge the more.
    for (const DonkeyKongFx::Shine& s : fx.shines(motion, t)) {
        const float much = light_near_edge(s.x, s.y, kW, kH, 12.0f, s.blast ? 130.0f : 95.0f);
        if (much > 0.0f) out.push_back({s.x, s.y, scaled(s.light, much * (s.blast ? 5.0f : 3.0f)), s.blast ? 100.0f : 62.0f, true});
    }
    // Its drums' flames and its fireball, on what is around them.
    const float held = blue(t), more = 1.0f + 0.8f * flare(t), left = power(t);
    for (size_t i = 0; i < std::size(kPieces); ++i) {
        const Piece& p = kPieces[i];
        if (p.kind != Flame && p.kind != Fire) continue;
        const double ahead = double(chance(uint32_t(i) + 1, 1));
        const float flicker = 0.86f + 0.09f * wave(t, 37.0, ahead) + 0.05f * wave(t, 21.0, 2.0 * ahead);
        const float x = float(p.px), y = p.kind == Flame ? float(p.py) - 90.0f : float(p.py);
        const Rgb warm{1.0f, 0.55f, 0.16f}, cold{0.20f, 0.45f, 1.0f};
        Rgb c = warm;
        if (p.kind == Fire)
            for (size_t k = 0; k < 3; ++k) c[k] += (cold[k] - c[k]) * held;
        out.push_back({game_x(x), game_y(y), scaled(c, (p.kind == Flame ? 1.5f : 0.9f) * flicker * more * left), 40.0f, true});
    }
    // The hammer: a golden light all over; Mario's portrait shines the most.
    if (held > 0.0f) {
        const float much = held * (0.85f + 0.15f * wave(t, 64.0, 0.0));
        for (const float x : {-70.0f, kW + 70.0f}) out.push_back({x, kH / 2.0f, scaled({1.0f, 0.68f, 0.22f}, 0.42f * much), 190.0f, false});
        out.push_back({game_x(5284.0f), game_y(3026.0f), scaled({1.0f, 0.75f, 0.35f}, 1.0f * much), 36.0f, true});
    }
    // Kong's portrait, with each thump.
    for (const Shock& s : thumps_.all)
        if (const float age = float(t - s.at) + 1.0f; age > 0.0f && age < 60.0f)
            out.push_back({game_x(2702.0f), game_y(3026.0f), scaled({1.0f, 0.55f, 0.30f}, 1.5f * std::min(1.0f, age / 3.0f) * std::exp(-age / 14.0f)), 40.0f, true});
    // Pauline's, when he is with her.
    if (const float age = float(t - won_) + 1.0f; age > 0.0f && age < kWonFrames) {
        const float much = std::min({1.0f, age / 20.0f, (kWonFrames - age) / 50.0f}) * (0.75f + 0.45f * beat(double(age), 44.0, 0.0));
        for (const float x : {2472.0f, 5506.0f}) out.push_back({game_x(x), game_y(498.0f), scaled({1.0f, 0.50f, 0.85f}, 1.6f * much), 52.0f, true});
    }
    // Red: his death, beating; the time nearly up, with each beat of the alarm.
    float red = 0.0f;
    if (const float age = float(t - dead_) + 1.0f; age > 0.0f && age < kAlarmFrames)
        red = 0.60f * (0.5f + 0.5f * wave(double(age), 26.0, -0.25)) * std::min(1.0f, (kAlarmFrames - age) / 30.0f);
    if (const float age = float(t - hurry_) + 1.0f; age > 0.0f && age < 40.0f) red = std::max(red, 0.38f * std::min(1.0f, age / 4.0f) * std::exp(-age / 11.0f));
    if (red > 0.01f)
        for (const float x : {-60.0f, kW + 60.0f}) out.push_back({x, kH / 2.0f, {red, 0.05f * red, 0.03f * red}, 190.0f, false});
    return out;
}

} // namespace ae
