#include "core/phoenix_bezel.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace ae {

namespace {

using B = PhoenixBezel;
constexpr double kTurn = 2.0 * std::numbers::pi, kNever = -1.0e6;
constexpr float kW = float(Phoenix::kScreenWidth), kH = float(Phoenix::kScreenHeight);
constexpr float kShriekFrames = 130.0f, kBurnFrames = 190.0f, kSweepFrames = 90.0f, kDiveFrames = 170.0f;
constexpr float kShoulder = 58.0f, kSpan = 405.0f; // of a wing, from the middle; its length

// Where they fly, the size of the small ones, how each beats its wings.
struct Nest {
    float x, y, size;
    double period, ahead;
};
constexpr Nest kNests[B::kBirds] = {{878.0f, 175.0f, 1.0f, 84.0, 0.0}, {668.0f, 668.0f, 0.548f, 57.0, 0.3}, {822.0f, 1070.0f, 0.548f, 61.0, 0.7}};

constexpr B::Row kRows[B::kLines] = {
    {2703.0f, 904.0f, 362.0f, 46.0f},   // insert coin, select game
    {2703.0f, 954.0f, 362.0f, 72.0f},   // the joystick
    {2701.0f, 1030.0f, 364.0f, 72.0f},  // one ship is added
    {2702.0f, 1106.0f, 364.0f, 48.0f},  // the barrier button
    {2701.0f, 1157.0f, 358.0f, 28.0f},  // game is over
    {2706.0f, 1214.0f, 350.0f, 54.0f},  // small birds
    {2706.0f, 1271.0f, 350.0f, 91.0f},  // big birds
    {2706.0f, 1365.0f, 350.0f, 54.0f},  // the mothership
};

// Exact however long the game lasts.
float wave(double t, double frames, double ahead) { return float(std::sin((std::fmod(t / frames, 1.0) + ahead) * kTurn)); }
float turn(double turns, double ahead) { return float(std::sin((std::fmod(turns, 1.0) + ahead) * kTurn)); }

float since(double t, double at) { return float(t - at) + 1.0f; }
float knock(float age, float rise, float fall) { return age <= 0.0f || age > fall * 8.0f ? 0.0f : std::min(1.0f, age / rise) * std::exp(-age / fall); }

float smooth(float u) {
    u = std::clamp(u, 0.0f, 1.0f);
    return u * u * (3.0f - 2.0f * u);
}
// 0 until a, 1 from b.
float ramp(float a, float b, float v) { return smooth((v - a) / (b - a)); }

B::Rgb scaled(B::Rgb c, float much) {
    for (float& v : c) v *= much;
    return c;
}
void add(B::Rgb& to, const B::Rgb& c, float much) {
    for (size_t k = 0; k < 3; ++k) to[k] += c[k] * much;
}
B::Rgb shown(const B::Rgb& c) {
    const float most = std::max({c[0], c[1], c[2]});
    return most > 1.0f ? scaled(c, 1.0f / most) : c;
}

// Always the same number in [0, 1) for the same two.
float chance(uint32_t a, uint32_t b) {
    uint32_t h = a * 0x9E3779B1u ^ (b + 0x7F4A7C15u) * 0x85EBCA6Bu;
    h ^= h >> 15;
    h *= 0x2C1B3C6Du;
    h ^= h >> 13;
    h *= 0x297A2D39u;
    h ^= h >> 16;
    return float(h >> 8) / 16777216.0f;
}

} // namespace

const B::Row& PhoenixBezel::row(int line) { return kRows[size_t(line)]; }

void PhoenixBezel::reset() {
    for (int i = 0; i < kBirds; ++i) flap_[size_t(i)] = {kNests[i].ahead, kNests[i].ahead};
    for (auto& h : hurt_) h.fill(kNever);
    lit_.fill(kNever);
    lines_.fill({});
    flashes_.clear();
    shot_ = dead_ = reborn_ = extra_ = dive_ = kNever;
    next_ = 0;
    diver_ = 1;
    look_ = {0.5f, 0.5f};
    shield_ = mother_ = playing_ = {};
    speed_ = {0.25f, 0.25f};
    sky_ = beat_ = {};
    rows_ = step_ = -1;
    valid_ = false;
}

void PhoenixBezel::update(const Phoenix& p) {
    const uint64_t f = p.frame_count();
    if (valid_ && f != frame_ + 1) reset(); // a state, a rewind
    const bool first = !valid_;
    const double now = double(f);
    frame_ = f;
    valid_ = true;

    const PhoenixEvents& e = p.events();
    const bool game = p.game_running();
    const int phase = game ? p.page_byte(p.page(), Phoenix::kPhase) : 0;
    if (first) { // in the middle of a game: as if it had been there all along
        look_.was = look_.now = game ? p.ship_x() / kW : 0.5f;
        playing_.was = playing_.now = game ? 1.0f : 0.0f;
        mother_.was = mother_.now = game && p.wave() >= 4 ? 1.0f : 0.0f;
    }
    std::erase_if(flashes_, [&](const Flash& s) { return now - s.at > 130.0; });
    for (const Phoenix::Blast& b : p.blasts()) {
        flashes_.push_back({b.x, b.y, b.kind, now});
        if (b.kind == 0) {
            // The small birds feel it, each in its turn.
            next_ = next_ % 2 + 1;
            auto& h = hurt_[size_t(next_)];
            std::rotate(h.begin(), h.end() - 1, h.end());
            h[0] = now;
            lit_[Small] = now;
        } else if (b.kind == 3) {
            std::rotate(hurt_[0].begin(), hurt_[0].end() - 1, hurt_[0].end());
            hurt_[0][0] = now;
            lit_[Big] = now;
        }
    }
    if (e.shot) {
        shot_ = now;
        shot_x_ = p.ship_x();
    }
    if (e.death) dead_ = now;
    if (e.last_life) lit_[Over] = now;
    if (e.extra_life) extra_ = lit_[Bonus] = now;
    // The wave is over: the mothership blows up, or the next wave is set.
    const int step = game ? p.page_byte(p.page(), 0x3B8) >> 1 : -1;
    if (e.mothership) {
        reborn_ = now;
        lit_[Mothership] = now;
    } else if (step >= 0 && step_ >= 0 && step != step_ && p.players() < 2 && now - reborn_ > 600.0 && now - dead_ > double(kShriekFrames)) {
        reborn_ = now;
    }
    step_ = step;
    if (game && phase == 1 && playing_.now < 0.1f) lit_[Ship] = now;
    if (game && p.shield_on()) lit_[Barrier] = now;
    for (int i = 0; i < kLines; ++i) {
        const bool on = now - lit_[size_t(i)] < (i == Over ? 240.0 : i == Ship ? 190.0 : 40.0);
        lines_[size_t(i)].follow(on ? 1.0f : 0.0f, on ? 0.22f : 0.06f);
    }

    look_.follow(game ? p.ship_x() / kW : 0.5f, 0.08f);
    shield_.follow(game && p.shield_on() ? 1.0f : 0.0f, 0.16f);
    mother_.follow(game && p.wave() >= 4 && phase != Phoenix::kPhaseMothershipDown ? 1.0f : 0.0f, 0.02f);
    playing_.follow(game ? 1.0f : 0.0f, 0.03f);

    // The stars run as the game's do, the last steps on average; never up.
    const int rows = p.sky_rows(), moved = rows_ < 0 ? 0 : rows - rows_;
    rows_ = rows;
    const float rush = std::max(knock(since(now, reborn_) - 20.0f, 30.0f, 55.0f) * 2.4f, 0.0f);
    speed_.follow(std::clamp(moved >= 0 && moved <= 4 ? float(moved) : speed_.now, 0.18f, 1.5f) + 5.5f * rush, rush > 0.05f ? 0.06f : 0.02f);
    sky_.go(double(speed_.now));
    beat_.go(1.0);

    // Now and then one dives.
    if (game && phase == Phoenix::kPhasePlay && now - dive_ > 760.0 + 300.0 * double(chance(uint32_t(f / 64), 5)) && now - reborn_ > double(kBurnFrames)) {
        dive_ = now;
        diver_ = 3 - diver_;
    }
    for (int i = 0; i < kBirds; ++i) {
        // Faster in a fight, when it is shaken, as it dives.
        const float shaken = knock(since(now, hurt_[size_t(i)][0]), 4.0f, 30.0f), dive = i == diver_ ? knock(since(now, dive_), 20.0f, 60.0f) : 0.0f;
        const double pace = 0.72 + 0.28 * double(playing_.now) + 0.25 * double(mother_.now) + 0.9 * double(shaken) + 0.7 * double(dive);
        flap_[size_t(i)].go(pace / kNests[i].period);
    }
}

float PhoenixBezel::between(double t) const { return float(std::clamp(t - double(frame_), 0.0, 1.0)); }

float PhoenixBezel::burning(int bird, double t) const { return since(t, reborn_) - 14.0f * float(bird); }

// The ship is hit: a quick rise, held, then calm again.
float PhoenixBezel::shriek(double t) const {
    const float age = since(t, dead_);
    return age <= 0.0f || age > kShriekFrames ? 0.0f : ramp(0.0f, 14.0f, age) * (1.0f - ramp(60.0f, kShriekFrames, age));
}

PhoenixBezel::Pose PhoenixBezel::pose(int bird, double t) const {
    const Nest& n = kNests[size_t(bird)];
    const float u = between(t), cry = shriek(t);
    const double flap = flap_[size_t(bird)].at(u);
    Pose p{};
    p.size = n.size;
    p.solid = 1.0f;

    float shaken = 0.0f;
    for (const double at : hurt_[size_t(bird)]) shaken = std::max(shaken, knock(since(t, at), 4.0f, 16.0f));

    // It hangs in the air: up as the wings go down, and drifts around its place.
    const float big = bird == 0 ? 1.0f : 0.0f, small = 1.0f - big, ahead = 0.31f * float(bird);
    p.x = n.x + (big * 14.0f + small * 62.0f) * wave(t, 530.0, double(ahead)) - 30.0f * n.size * shaken;
    p.y = n.y + 17.0f * n.size * turn(flap, 0.30) + (big * 10.0f + small * 26.0f) * wave(t, 390.0, double(ahead) + 0.4) - 10.0f * shaken;
    p.roll = -(big * 0.025f + small * 0.09f) * wave(t, 530.0, double(ahead) + 0.25) - 0.16f * shaken + 0.05f * cry * wave(t, 23.0, 0.0);

    // The dive: it banks, comes near, and goes back.
    float dive = 0.0f;
    if (const float age = since(t, dive_); bird == diver_ && age > 0.0f && age < kDiveFrames) {
        const float s = age / kDiveFrames;
        dive = std::sin(s * float(kTurn) / 2.0f);
        dive *= dive;
        p.size *= 1.0f + 0.62f * dive;
        p.x += 120.0f * std::sin(s * float(kTurn)) - 60.0f * dive;
        p.y += 70.0f * dive;
        p.roll += 0.42f * std::sin(s * float(kTurn));
    }
    p.size *= 1.0f + 0.10f * cry + 0.012f * wave(t, 390.0, double(ahead));
    p.y -= 18.0f * n.size * cry;

    // The wings: the arm leads, the feathers follow. High and wide for a shriek.
    const float much = (1.0f - 0.65f * cry) * (1.0f + 0.25f * shaken) * (1.0f - 0.35f * dive);
    const float arm = 0.08f + 0.34f * much * turn(flap, 0.0) + 0.42f * cry - 0.10f * dive;
    const float hand = 0.02f + 0.46f * much * turn(flap, -0.17) + 0.20f * cry + 0.12f * dive + 0.05f * cry * wave(t, 11.0, 0.0);
    float x = 0.0f, y = 0.0f;
    for (int i = 0; i <= kJoints; ++i) {
        p.wing[size_t(i)] = {x, y};
        const float s = (float(i) + 0.5f) / float(kJoints), a = arm * smooth(s / 0.25f) + (hand - arm) * ramp(0.25f, 1.0f, s), l = kSpan / float(kJoints);
        x += l * std::cos(a);
        y -= l * std::sin(a);
    }
    p.turned = 1.0f - 0.16f * much * std::max(0.0f, turn(flap, 0.25)) + 0.06f * much * turn(flap, 0.75);

    p.look = (2.0f * look_.at(u) - 1.0f) * 7.0f + 2.0f * wave(t, 290.0, double(ahead));
    p.nod = 3.0f * turn(flap, 0.45) + 9.0f * cry;
    p.tail = 9.0f * wave(t, 170.0, double(ahead)) + 5.0f * turn(flap, 0.6);
    p.claws = 9.0f * turn(flap, 0.55) - 14.0f * dive;
    p.open = 0.05f * wave(t, 210.0, double(ahead)) + 0.30f * cry + 0.24f * dive;

    // The fire takes, nothing is left but flames, and it comes out of them.
    if (const float age = burning(bird, t); age > 0.0f && age < kBurnFrames) {
        p.fire = ramp(0.0f, 26.0f, age) * (1.0f - ramp(100.0f, kBurnFrames, age));
        p.solid = 1.0f - ramp(24.0f, 52.0f, age) * (1.0f - ramp(82.0f, 116.0f, age));
        p.gold = ramp(0.0f, 30.0f, age) * (1.0f - ramp(105.0f, kBurnFrames, age));
    }
    p.fire = std::max(p.fire, 0.55f * shaken);
    p.gold = std::max(p.gold, 0.35f * shaken);

    p.eyes = std::max({0.30f + 0.15f * wave(t, 130.0, double(ahead)) + 0.25f * mother_.at(u), cry, 0.9f * dive, p.gold}) * (0.55f + 0.45f * playing_.at(u));
    p.eye_light = {1.0f, 0.16f + 0.55f * p.gold, 0.08f};
    return p;
}

std::array<float, 2> PhoenixBezel::place(const Pose& p, float u, float v) {
    float x = u, y = v;
    const float side = u < 0.0f ? -1.0f : 1.0f, out = std::abs(u) - kShoulder;
    // The legs hang under the wings and are not theirs.
    const float leg = ramp(152.0f, 182.0f, v) * (1.0f - ramp(120.0f, 150.0f, std::abs(u)));
    if (out > 0.0f && leg < 1.0f) {
        const float at = std::min(out / kSpan, 1.08f) * float(kJoints);
        const int i = std::min(int(at), kJoints - 1);
        const auto &a = p.wing[size_t(i)], &b = p.wing[size_t(i) + 1];
        const float k = at - float(i), dx = b[0] - a[0], dy = b[1] - a[1], l = std::max(1.0f, std::hypot(dx, dy));
        // Half upright, half across the wing: feathers fan out a little.
        const float line = 52.0f, off = (v - line) * (1.0f + (p.turned - 1.0f) * ramp(0.0f, 80.0f, out));
        const float nx = -0.5f * dy / l, ny = 0.5f + 0.5f * dx / l;
        const float wx = side * (kShoulder + a[0] + dx * k + nx * off), wy = line + a[1] + dy * k + ny * off;
        x = wx + (x - wx) * leg;
        y = wy + (y - wy) * leg;
    }
    const float middle = 1.0f - ramp(45.0f, 90.0f, std::abs(u));
    // The head, down to the chin.
    const float head = middle * (1.0f - ramp(100.0f, 175.0f, v));
    x += p.look * head;
    y += p.nod * head;
    // The tail between the legs, the legs and their claws.
    const float low = ramp(165.0f, 330.0f, v), tail = 1.0f - ramp(20.0f, 42.0f, std::abs(u));
    x += p.tail * low * tail + (p.claws * low + (u * p.open) * ramp(200.0f, 330.0f, v)) * (1.0f - tail) * leg;
    y -= std::abs(p.open) * 26.0f * low * (1.0f - tail) * leg;
    const float c = std::cos(p.roll) * p.size, s = std::sin(p.roll) * p.size, dy = y - 110.0f;
    return {p.x + x * c - dy * s, p.y + 110.0f * p.size + x * s + dy * c};
}

float PhoenixBezel::flicker(int bird, double t) { return float(std::fmod(t / 5.0 + 1.3 * double(bird), 4.0)); }

PhoenixBezel::Ember PhoenixBezel::ember(int bird, int which, double t) const {
    const Nest& n = kNests[size_t(bird)];
    const uint32_t id = uint32_t(bird * 97 + which);
    const auto r = [&](uint32_t k) { return chance(id, k); };
    Ember out{};
    const auto fly = [&](float age, float life, float rise, float spread, float strength) {
        const float s = age / life;
        if (s <= 0.0f || s >= 1.0f) return;
        const float from = (2.0f * r(1) - 1.0f), slow = 1.0f - std::exp(-2.2f * s);
        out.x = n.x + from * 400.0f * n.size + ((r(2) - 0.5f) * spread + 16.0f * std::sin(age * 0.09f + 6.0f * r(3))) * slow;
        out.y = n.y + (60.0f + 130.0f * r(4) * (1.0f - std::abs(from))) * n.size + rise * slow * (0.6f + 0.8f * r(5));
        out.size = (2.6f + 4.2f * r(6)) * (0.75f + 0.25f * n.size) * (1.0f - 0.6f * s);
        out.light = strength * std::min(1.0f, age / 5.0f) * (1.0f - s) * (0.75f + 0.25f * std::sin(age * 0.7f + 9.0f * r(7)));
        out.heat = 1.0f - s;
    };
    // Up from the fire, all along it; then down from a bird that was shaken.
    if (const float age = burning(bird, t); age > 0.0f && age < kBurnFrames + 90.0f) fly(age - 10.0f - 110.0f * r(8), 60.0f + 50.0f * r(9), -330.0f, 160.0f, 1.0f);
    if (out.light <= 0.0f && which < 14) fly(since(t, hurt_[size_t(bird)][0]) - 3.0f * r(8), 34.0f + 26.0f * r(9), 150.0f * n.size + 60.0f, 190.0f, 0.9f);
    return out;
}

PhoenixBezel::Star PhoenixBezel::star(int which, double t) const {
    const auto r = [&](uint32_t k) { return chance(uint32_t(which) + 1000u, k); };
    constexpr Rgb kLights[] = {{0.85f, 0.85f, 0.90f}, {0.95f, 0.12f, 0.10f}, {0.20f, 0.55f, 1.0f}, {1.0f, 0.75f, 0.25f}, {0.95f, 0.45f, 0.70f}, {0.70f, 0.80f, 0.95f}};
    const float deep = r(1) * r(1), near = 0.16f + 0.74f * deep; // most are far away
    const float unit = kGameHigh / kH, u = between(t), speed = speed_.at(u) * near * unit;
    Star s{};
    s.trail = std::max(0.0f, speed - 5.0f) * 5.0f;
    s.size = 3.0f + 3.6f * near;
    const float round = kHeight + 160.0f;
    s.x = r(2) * kWidth;
    s.y = float(std::fmod(double(r(3) * round) + sky_.at(u) * double(near * unit), double(round))) - 80.0f;
    const float twinkle = 0.80f + 0.20f * wave(t, 90.0 + 130.0 * double(r(4)), double(r(5)));
    s.light = scaled(kLights[size_t(r(6) * 5.999f)], (0.55f + 0.60f * near) * twinkle);
    return s;
}

std::vector<BezelLamp> PhoenixBezel::lamps(double t) const {
    std::vector<BezelLamp> out;
    const float u = between(t);
    for (const Flash& s : flashes_) {
        const float age = since(t, s.at);
        if (age <= 0.0f) continue;
        if (s.kind == 0 || s.kind == 3) {
            const float wide = s.kind == 3 ? 1.35f : 1.0f, left = std::min(1.0f, age / 3.0f) * std::max(0.0f, 1.0f - age / (30.0f * wide));
            const float hot = std::clamp(1.0f - age / 10.0f, 0.0f, 1.0f);
            const Rgb c = s.kind == 3 ? Rgb{1.0f, 0.62f + 0.3f * hot, 0.25f + 0.6f * hot} : Rgb{1.0f, 0.50f + 0.4f * hot, 0.35f + 0.5f * hot};
            const float edge = light_near_edge(s.x, s.y, kW, kH, 10.0f, 120.0f);
            if (left > 0.0f) out.push_back({s.x, s.y, scaled(c, (0.45f + 4.6f * edge) * wide * left), 92.0f * wide, true});
        } else {
            // The ship, or the mothership: all of the bezel.
            const bool mother = s.kind == 1;
            const float much = std::min(1.0f, age / 4.0f) * std::exp(-age / (mother ? 42.0f : 26.0f));
            out.push_back({s.x, s.y, scaled(mother ? Rgb{1.0f, 0.72f, 0.38f} : Rgb{1.0f, 0.55f, 0.25f}, (mother ? 2.4f : 1.9f) * much), 260.0f, false});
        }
    }
    // The shot, as it leaves; the force field.
    if (const float much = knock(since(t, shot_), 2.0f, 7.0f); much > 0.01f) out.push_back({shot_x_, 214.0f, scaled({1.0f, 0.95f, 0.70f}, 0.7f * much), 60.0f, true});
    if (const float much = shield_.at(u); much > 0.01f)
        out.push_back({look_.at(u) * kW, 224.0f, scaled({0.25f, 0.85f, 1.0f}, much * (1.45f + 0.20f * wave(t, 24.0, 0.0))), 150.0f, false});
    // The mothership is there: violet, and it breathes.
    if (const float much = mother_.at(u); much > 0.01f) out.push_back({kW / 2.0f, 70.0f, scaled({0.72f, 0.30f, 1.0f}, much * (0.62f + 0.22f * wave(t, 96.0, 0.0))), 210.0f, false});
    // A death: red, from both sides.
    if (const float cry = shriek(t); cry > 0.01f)
        for (const float x : {-150.0f, kW + 190.0f}) out.push_back({x, 100.0f, scaled({1.0f, 0.12f, 0.05f}, 0.85f * cry), 150.0f, false});
    // The birds' own fire.
    for (int i = 0; i < kBirds; ++i) {
        const float age = burning(i, t);
        if (age <= 0.0f || age >= kBurnFrames) continue;
        const float much = ramp(0.0f, 26.0f, age) * (1.0f - ramp(100.0f, kBurnFrames, age)) * (0.9f + 0.1f * wave(t, 26.0, 0.3 * double(i)));
        out.push_back({(kNests[i].x - kGameX) * kW / kGameWide, (kNests[i].y + 90.0f - kGameY) * kH / kGameHigh, scaled({1.0f, 0.55f, 0.15f}, 1.9f * much), i == 0 ? 85.0f : 55.0f, false});
    }
    return out;
}

PhoenixBezel::Rgb PhoenixBezel::halo(float along, double t) const {
    const float u = between(t);
    Rgb out{};
    add(out, {0.35f, 0.75f, 0.80f}, 0.10f + 0.07f * wave(t, 260.0, double(along) * 0.4));
    add(out, {0.15f, 0.80f, 1.0f}, 0.95f * shield_.at(u) * (0.88f + 0.12f * wave(t, 24.0, -double(along))));
    add(out, {0.70f, 0.20f, 1.0f}, mother_.at(u) * (0.50f + 0.28f * wave(t, 96.0, 0.0)));
    add(out, {1.0f, 0.10f, 0.05f}, 0.95f * shriek(t));
    add(out, {1.0f, 0.45f, 0.10f}, 0.45f * std::max(knock(since(t, lit_[Small]), 3.0f, 14.0f), 1.3f * knock(since(t, lit_[Big]), 3.0f, 18.0f)));
    if (const float age = burning(0, t); age > 0.0f && age < kBurnFrames)
        add(out, {1.0f, 0.55f, 0.12f}, ramp(0.0f, 30.0f, age) * (1.0f - ramp(90.0f, kBurnFrames, age)) * (0.80f + 0.12f * wave(t, 37.0, double(along) * 2.0) + 0.08f * wave(t, 21.0, -double(along) * 3.0)));
    return shown(out);
}

PhoenixBezel::Rgb PhoenixBezel::letters(float along, double t) const {
    Rgb out{};
    // A gleam that crosses them now and then; gold for a wave done, a ship won.
    const auto gleam = [&](float age, float frames, float wide, const Rgb& c, float much) {
        if (age <= 0.0f || age >= frames) return;
        const float d = (along - (age / frames * 1.5f - 0.25f)) / wide;
        add(out, c, much * std::exp(-d * d));
    };
    gleam(float(std::fmod(t, 620.0)), 95.0f, 0.07f, {1.0f, 1.0f, 0.85f}, 0.55f);
    gleam(since(t, reborn_) - 30.0f, kSweepFrames, 0.16f, {1.0f, 0.70f, 0.25f}, 1.0f);
    gleam(since(t, extra_), kSweepFrames, 0.16f, {0.6f, 1.0f, 0.7f}, 1.0f);
    add(out, {0.9f, 0.10f, 0.05f}, 0.5f * shriek(t));
    return shown(out);
}

PhoenixBezel::Rgb PhoenixBezel::row_light(int line, double t) const {
    const float u = between(t);
    // Nobody plays: how to start, softly.
    const float much = line == Start ? (1.0f - playing_.at(u)) * (0.42f + 0.30f * wave(t, 150.0, 0.0)) : lines_[size_t(line)].at(u);
    const Rgb c = line == Over ? Rgb{0.95f, 0.10f, 0.0f} : line == Barrier ? Rgb{0.25f, 0.55f, 0.25f} : line == Bonus ? Rgb{0.35f, 0.75f, 0.10f} : Rgb{0.90f, 0.48f, 0.0f};
    return scaled(c, much);
}

} // namespace ae
