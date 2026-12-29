#include "core/berzerk_bezel.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace ae {

namespace {

using B = BerzerkBezel;
constexpr double kTurn = 2.0 * std::numbers::pi, kNever = -1.0e6;
constexpr float kW = float(Berzerk::kScreenWidth), kH = float(Berzerk::kScreenHeight);
constexpr float kShotFrames = 7.0f, kDeathFrames = 110.0f, kWonFrames = 420.0f, kClearFrames = 130.0f;

// The visors: the middle of the black under the mask, how far the eye goes to
// each side, its size.
struct Visor {
    float x, y, reach, size;
};
constexpr Visor kVisors[B::kEyes] = {
    {2337.0f, 722.0f, 88.0f, 25.0f}, // the one being shot, always in sight: the last to go out
    {2209.0f, 351.0f, 88.0f, 25.0f}, // behind it
    {625.0f, 2006.0f, 28.0f, 11.0f},  // far away, left
    {7290.0f, 1604.0f, 21.0f, 9.0f}, // far away, right
    {5442.0f, 490.0f, 108.0f, 33.0f}, // the big one
};
// Where the drawing's two bursts are, and the middle of the man's face.
constexpr float kLeftBurst[2] = {2030.0f, 700.0f}, kRightBurst[2] = {7290.0f, 1560.0f}, kFace[2] = {5760.0f, 2760.0f};

constexpr B::Patch kPatches[] = {
    {1480.0f, 340.0f, 1270.0f, 900.0f, 32, 23},   // the robot being shot, its hand
    {340.0f, 1720.0f, 570.0f, 640.0f, 18, 20},    // the far one, left
    {2240.0f, 1900.0f, 500.0f, 760.0f, 14, 21},   // the hero's gun
    {5760.0f, 340.0f, 2240.0f, 1880.0f, 52, 44},  // the fist, the explosion, the far one, right
    {5150.0f, 2040.0f, 1230.0f, 1389.0f, 54, 60}, // the face
};

// Exact however long the game lasts.
float wave(double t, double frames, double ahead) { return float(std::sin((std::fmod(t / frames, 1.0) + ahead) * kTurn)); }

// How long ago, and what is left of it: a quick rise, then a slow fall.
float since(double t, double at) { return float(t - at) + 1.0f; }
float knock(float age, float rise, float fall) { return age <= 0.0f || age > fall * 8.0f ? 0.0f : std::min(1.0f, age / rise) * std::exp(-age / fall); }
template <class L> float knocks(const L& all, double t, float rise, float fall) {
    float most = 0.0f;
    for (const double at : all.at) most = std::max(most, knock(since(t, at), rise, fall));
    return most;
}

B::Rgb scaled(B::Rgb c, float much) {
    for (float& v : c) v *= much;
    return c;
}

// A colour of the game at its brightest.
B::Rgb bright(uint32_t c) {
    B::Rgb out{float(c >> 16 & 255), float(c >> 8 & 255), float(c & 255)};
    const float most = std::max({out[0], out[1], out[2], 1.0f});
    return scaled(out, 1.0f / most);
}

float smooth(float u) {
    u = std::clamp(u, 0.0f, 1.0f);
    return u * u * (3.0f - 2.0f * u);
}

} // namespace

std::span<const B::Patch> BerzerkBezel::patches() { return kPatches; }

void BerzerkBezel::reset() {
    shots_.clear();
    left_hits_.clear();
    right_hits_.clear();
    robot_shots_.clear();
    dead_ = last_dead_ = cleared_ = kNever;
    eyes_.fill({0.8f, 0.8f});
    otto_ = speech_ = wall_ = {};
    look_x_ = look_y_ = {0.5f, 0.5f};
    walk_ = walk_was_ = 0.0;
    colour_ = {1.0f, 0.85f, 0.1f};
    robots_ = 0;
    valid_ = false;
}

void BerzerkBezel::update(const Berzerk& b, const BerzerkFx& fx) {
    const uint64_t f = b.frame_count();
    if (valid_ && f != frame_ + 1) reset(); // a state, a rewind
    const double now = double(f);
    frame_ = f;
    valid_ = true;

    const BerzerkEvents& e = b.events();
    if (e.shot) shots_.add(now);
    if (e.robot_shot) robot_shots_.add(now);
    if (e.death) dead_ = now;
    if (e.last_life) last_dead_ = now;
    if (e.extra_life) cleared_ = now;
    for (const BerzerkFx::Burst& s : fx.bursts())
        if (s.born == now) (s.x < kW / 2.0f ? left_hits_ : right_hits_).add(now);

    const bool game = b.game_running(), known = game && fx.room_known();
    if (known && fx.robots_left() == 0 && robots_ > 0) cleared_ = now;
    robots_ = known ? fx.robots_left() : 0;
    const Rgb to = bright(fx.robot_colour());
    for (size_t k = 0; k < 3; ++k) colour_[k] += (to[k] - colour_[k]) * 0.1f;

    // Their eyes: as many as there are robots left, for as many as there were.
    const bool won = now - last_dead_ < double(kWonFrames);
    for (int i = 0; i < kEyes; ++i) {
        const float share = float(kEyes) * float(fx.robots_left()) / float(std::max(1, fx.room_robots()));
        const float on = won ? 1.25f : !game ? 0.75f : !known || share > float(i) + 0.001f ? 1.0f : 0.0f;
        eyes_[size_t(i)].follow(on, 0.12f);
    }
    float x = 0.0f, y = 0.0f;
    uint32_t rgb = 0;
    const bool otto = game && fx.things().otto(now, true, x, y, rgb) != nullptr;
    otto_.follow(otto ? 1.0f : 0.0f, 0.05f);
    speech_.follow(b.speaking() ? 1.0f : 0.0f, 0.15f);
    wall_.follow(game && fx.room_change() == BerzerkFx::Room::None ? 1.0f : 0.0f, 0.08f);
    look_x_.follow(game ? float(b.peek(Berzerk::kPlayerX)) / kW : 0.5f, 0.10f);
    look_y_.follow(game ? float(b.peek(Berzerk::kPlayerY)) / float(BerzerkFx::kMazeHeight) : 0.5f, 0.10f);
    walk_was_ = walk_;
    walk_ += (1.0 + 0.9 * double(otto_.now)) / 58.0;
}

float BerzerkBezel::between(double t) const { return float(std::clamp(t - double(frame_) + 1.0, 0.0, 1.0)); }

// The robots' voice: it comes and goes, three times a second at most.
float BerzerkBezel::voice(double t) const { return speech_.at(between(t)) * (0.5f + 0.5f * wave(t, 22.0, 0.0)); }

BerzerkBezel::Eye BerzerkBezel::eye(int robot, double t) const {
    const Visor& v = kVisors[size_t(robot)];
    const float u = between(t), alert = otto_.at(u);
    // It rests a little at each end.
    const float slide = std::clamp(1.25f * wave(t, 170.0 + 17.0 * double(robot), 0.37 * double(robot)), -1.0f, 1.0f);
    const float toward = std::clamp((kGameX + look_x_.at(u) * kGameWide - v.x) / 1800.0f, -1.0f, 1.0f);
    const float place = slide + (toward - slide) * alert;
    const float much = eyes_[size_t(robot)].at(u) * (0.80f + 0.35f * voice(t) + 0.45f * knocks(robot_shots_, t, 3.0f, 9.0f) + 0.15f * alert);
    // The visor is a bowl: the eye rises at its ends.
    Eye out{v.x + v.reach * place, v.y - 0.16f * v.reach * place * place, v.size, scaled(colour_, much)};
    const auto to = moved(pulls(t), out.x, out.y);
    out.x = to[0];
    out.y = to[1];
    return out;
}

float BerzerkBezel::shot(double t) const {
    float last = 99.0f;
    for (const double at : shots_.at)
        if (const float age = since(t, at); age >= 0.0f) last = std::min(last, age / kShotFrames);
    return last;
}

float BerzerkBezel::impact(double t) const { return knocks(shots_, t - double(kShotFrames), 2.0f, 9.0f); }

std::vector<BezelLamp> BerzerkBezel::lamps(const Berzerk& b, const BerzerkFx& fx, double t) const {
    std::vector<BezelLamp> out;
    const float u = between(t);
    // The walls, a faint blue around the picture.
    const float still = wall_.at(u) * (0.9f + 0.1f * wave(t, 190.0, 0.0));
    if (still > 0.02f)
        for (const auto& [x, y] : {std::array{8.0f, 60.0f}, {8.0f, 150.0f}, {248.0f, 60.0f}, {248.0f, 150.0f}, {70.0f, 6.0f}, {186.0f, 6.0f}, {70.0f, 206.0f}, {186.0f, 206.0f}})
            out.push_back({x, y, scaled({0.12f, 0.25f, 1.0f}, 0.75f * still), 34.0f, true});
    // From a room to the next: the light goes with the room.
    if (fx.room_change() == BerzerkFx::Room::Slide) {
        const float s = fx.slide_share(t), much = 1.5f * std::sin(s * float(kTurn) / 2.0f), way = s * 1.4f - 0.2f;
        const int to = fx.slide_way();
        const float x = to == 2 ? kW * (1.0f - way) : to == 3 ? kW * way : kW / 2.0f, y = to == 0 ? kH * (1.0f - way) : to == 1 ? kH * way : kH / 2.0f;
        out.push_back({x, y, scaled({0.15f, 0.35f, 1.0f}, much), 120.0f, false});
    }
    // The game's own: the nearer an edge the more.
    using Kind = BerzerkFx::Shine::Kind;
    for (const BerzerkFx::Shine& s : fx.shines(b, t)) {
        const bool blast = s.kind == Kind::Burst;
        const float much = light_near_edge(s.x, s.y, kW, kH, blast ? 10.0f : 4.0f, blast ? 120.0f : s.kind == Kind::Shot ? 50.0f : 100.0f);
        switch (s.kind) {
        case Kind::Shot: out.push_back({s.x, s.y, scaled(s.light, 2.6f * much), 34.0f, true}); break;
        case Kind::Burst: out.push_back({s.x, s.y, scaled(s.light, 5.0f * much), 88.0f, true}); break;
        case Kind::Zap: out.push_back({s.x, s.y, scaled(s.light, 2.2f * much), 36.0f, true}); break;
        case Kind::Otto: out.push_back({s.x, s.y, scaled(s.light, 0.5f + 3.2f * much), 72.0f, true}); break;
        // The player, electrocuted: all of it.
        case Kind::Shock: out.push_back({s.x, s.y, scaled(s.light, 1.7f), 260.0f, false}); break;
        }
    }
    // Evil Otto is there: a red light that beats at the sides.
    if (const float alert = otto_.at(u); alert > 0.02f)
        for (const float x : {-190.0f, kW + 190.0f}) out.push_back({x, kH / 2.0f, scaled({1.0f, 0.10f, 0.05f}, alert * (0.38f + 0.24f * wave(t, 64.0, 0.0))), 150.0f, false});
    // The hero's shot, on the robot and on himself.
    const auto at = [](const float (&p)[2]) { return std::array{(p[0] - kGameX) * kW / kGameWide, (p[1] - kGameY) * kH / kGameHigh}; };
    if (const float much = knocks(shots_, t, 2.0f, 8.0f); much > 0.01f) out.push_back({at(kGun)[0], at(kGun)[1], scaled({0.35f, 1.0f, 0.55f}, 1.1f * much), 26.0f, true});
    if (const float much = impact(t); much > 0.01f) out.push_back({at(kTarget)[0], at(kTarget)[1], scaled({0.65f, 1.0f, 0.70f}, 1.2f * much), 32.0f, true});
    // The two bursts of the drawing, with the robots'.
    if (const float much = knocks(left_hits_, t, 3.0f, 15.0f); much > 0.01f) out.push_back({at(kLeftBurst)[0], at(kLeftBurst)[1], scaled({1.0f, 0.70f, 0.30f}, 2.6f * much), 60.0f, true});
    if (const float much = knocks(right_hits_, t, 3.0f, 15.0f); much > 0.01f) out.push_back({at(kRightBurst)[0], at(kRightBurst)[1], scaled({1.0f, 0.55f, 0.20f}, 2.6f * much), 60.0f, true});
    return out;
}

BerzerkBezel::Rgb BerzerkBezel::glow(float x, float y, double t) const {
    Rgb out{};
    const auto add = [&](const Rgb& c, float much) {
        for (size_t k = 0; k < 3; ++k) out[k] += c[k] * much;
    };
    // The fire smoulders.
    add({1.0f, 0.85f, 0.7f}, 0.10f + 0.045f * (wave(t, 210.0, double(x) / 1900.0 + double(y) / 2600.0) + wave(t, 143.0, double(y) / 1500.0 - double(x) / 3100.0)));
    // A blast: a ring that goes away from its burst, and the burst itself.
    const auto blast = [&](const float (&from)[2], const Rgb& c, float age, float speed, float strength) {
        if (age <= 0.0f || age > 150.0f) return;
        const float far = std::sqrt((x - from[0]) * (x - from[0]) + (y - from[1]) * (y - from[1])), ring = (far - age * speed) / 420.0f;
        add(c, strength * std::exp(-ring * ring) * std::exp(-age / 34.0f) + strength * 0.8f * knock(age, 3.0f, 15.0f) / (1.0f + far * far / (520.0f * 520.0f)));
    };
    for (const double at : left_hits_.at) blast(kLeftBurst, {1.0f, 0.9f, 0.6f}, since(t, at), 62.0f, 0.75f);
    for (const double at : right_hits_.at) blast(kRightBurst, {1.0f, 0.85f, 0.5f}, since(t, at), 62.0f, 0.75f);
    if (const float much = impact(t); much > 0.01f) {
        const float far = std::hypot(x - kTarget[0], y - kTarget[1]) / 380.0f;
        add({0.6f, 1.0f, 0.65f}, 0.45f * much / (1.0f + far * far));
    }
    // The player's death: the rays around the man's face, then all of them.
    if (const float age = since(t, dead_); age > 0.0f && age < kDeathFrames) blast(kFace, {0.6f, 0.75f, 1.0f}, age, 75.0f, 0.95f);
    // The room is cleared, or a life won: gold runs from the left to the right.
    if (const float age = since(t, cleared_); age > 0.0f && age < kClearFrames) {
        const float at = (x - age * 75.0f) / 600.0f;
        add({1.0f, 0.85f, 0.35f}, 0.8f * std::exp(-at * at));
    }
    // No more than can be shown, its colour kept.
    if (const float most = std::max({out[0], out[1], out[2]}); most > 1.0f) return scaled(out, 1.0f / most);
    return out;
}

std::vector<BerzerkBezel::Pull> BerzerkBezel::pulls(double t) const {
    std::vector<Pull> out;
    const float u = between(t), alert = otto_.at(u);
    // The robot being shot, thrown back with each one that blows up; its hand
    // flies off. A little with each shot.
    const float hit = std::max(knocks(left_hits_, t, 3.0f, 15.0f), 0.75f * knocks(right_hits_, t, 3.0f, 15.0f)), push = std::max(hit, 0.35f * impact(t));
    out.push_back({2345.0f, 760.0f, 400.0f, 415.0f, 0.50f, 34.0f * push, -16.0f * push + 3.0f * wave(t, 160.0, 0.2), 0.0f, 0.045f * push});
    out.push_back({1810.0f, 850.0f, 330.0f, 330.0f, 0.55f, -46.0f * push, 24.0f * push + 6.0f * wave(t, 130.0, 0.0), 0.0f, -0.10f * push + 0.012f * wave(t, 170.0, 0.4)});
    // The two far away, walking.
    const double steps = walk_was_ + (walk_ - walk_was_) * double(u);
    const auto walks = [&](float x, float y, float rx, float ry, float size, double ahead) {
        const float s = wave(steps, 2.0, ahead);
        out.push_back({x, y, rx, ry, 0.70f, 4.0f * size * s, -13.0f * size * std::abs(wave(steps, 2.0, ahead + 0.25)), 0.03f * alert, 0.045f * s});
    };
    walks(625.0f, 2030.0f, 255.0f, 300.0f, 1.0f, 0.0);
    // The explosion behind the right one swells.
    const float swell = 0.012f * wave(t, 95.0, 0.0) + 0.008f * wave(t, 41.0, 0.3) + 0.09f * knocks(right_hits_, t, 3.0f, 18.0f);
    out.push_back({7290.0f, 1500.0f, 700.0f, 700.0f, 0.45f, 0.0f, 0.0f, swell, 0.0f});
    walks(7290.0f, 1610.0f, 225.0f, 240.0f, 0.8f, 0.3);
    // The fist: it breathes, and strikes when the player dies.
    const float dead = knock(since(t, dead_), 5.0f, 24.0f), punch = std::max(1.35f * dead, 0.28f * knocks(robot_shots_, t, 3.0f, 10.0f));
    out.push_back({6560.0f, 1080.0f, 640.0f, 560.0f, 0.42f, 40.0f * punch + 3.0f * wave(t, 200.0, 0.0), 46.0f * punch + 5.0f * wave(t, 200.0, 0.1),
                   0.11f * punch + 0.006f * wave(t, 200.0, 0.2) + 0.015f * alert, 0.0f});
    // The hero's gun kicks.
    const float kick = knocks(shots_, t, 2.0f, 6.0f);
    out.push_back({2545.0f, 2170.0f, 190.0f, 250.0f, 0.45f, 5.0f * kick, 16.0f * kick, 0.0f, 0.0f});
    // The man: his eyes follow the player, he trembles when the player dies.
    out.push_back({5770.0f, 2760.0f, 490.0f, 640.0f, 0.50f, 7.0f * dead * wave(t, 6.0, 0.0), 5.0f * dead * wave(t, 7.0, 0.3), 0.045f * dead, 0.0f});
    const float lx = 2.0f * look_x_.at(u) - 1.0f, ly = 2.0f * look_y_.at(u) - 1.0f;
    out.push_back({5594.0f, 2718.0f, 62.0f, 62.0f, 0.50f, 9.0f + 9.0f * lx, 10.0f * ly, 0.0f, 0.0f});
    out.push_back({5738.0f, 3034.0f, 56.0f, 56.0f, 0.50f, 5.0f + 6.0f * lx, 7.0f * ly, 0.0f, 0.0f});
    return out;
}

std::array<float, 2> BerzerkBezel::moved(const std::vector<Pull>& pulls, float x, float y) {
    std::array<float, 2> out{x, y};
    for (const Pull& p : pulls) {
        const float dx = x - p.x, dy = y - p.y;
        if (std::abs(dx) >= p.rx || std::abs(dy) >= p.ry) continue;
        const float far = std::hypot(dx / p.rx, dy / p.ry);
        if (far >= 1.0f) continue;
        const float much = smooth((1.0f - far) / (1.0f - p.firm));
        out[0] += much * (p.dx + dx * p.grow - dy * p.turn);
        out[1] += much * (p.dy + dy * p.grow + dx * p.turn);
    }
    return out;
}

} // namespace ae
