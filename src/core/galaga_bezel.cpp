#include "core/galaga_bezel.h"

#include "core/galaga_bezel_pieces.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace ae {

namespace {

using B = GalagaBezel;
constexpr double kTurn = 2.0 * std::numbers::pi, kNever = -1.0e6;
constexpr float kTurnF = float(kTurn);
constexpr float kW = float(Galaga::kScreenWidth), kH = float(Galaga::kScreenHeight);
constexpr float kFuryFrames = 150.0f;
constexpr int kStage = 0x9821; // the stage of the player up, from 1 (verified on the ROM)

// How long each family takes for a beat, frames.
constexpr double kPeriods[B::kKinds] = {17.0, 38.0, 74.0, 52.0, 46.0};
// Each squadron's loop: across, how wide, which way round.
struct Road {
    float x, radius, way;
};
constexpr Road kRoads[7] = {{270.0f, 160.0f, -1.0f}, {755.0f, 185.0f, 1.0f}, {1170.0f, 165.0f, 1.0f}, {2805.0f, 165.0f, -1.0f}, {3225.0f, 185.0f, -1.0f}, {3740.0f, 160.0f, 1.0f}, {1890.0f, 120.0f, 1.0f}};
constexpr float kLoopY = 820.0f, kFrom = B::kHeight + 260.0f;

// Exact however long the game lasts.
float wave(double t, double frames, double ahead) { return float(std::sin((std::fmod(t / frames, 1.0) + ahead) * kTurn)); }
float turn(double turns) { return float(std::sin(std::fmod(turns, 1.0) * kTurn)); }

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

std::span<const B::Piece> GalagaBezel::pieces() { return galaga_pieces::kPieces; }

GalagaBezel::GalagaBezel() {
    std::array<int, 8> count{};
    for (const Piece& p : pieces()) rank_.push_back(count[size_t(p.squad)]++);
    reset();
}

void GalagaBezel::reset() {
    beat_ = {};
    loop_.assign(pieces().size(), kNever);
    hurt_.assign(pieces().size(), kNever);
    next_ = {};
    flashes_.clear();
    flight_ = dead_ = extra_ = shot_ = kNever;
    beam_ = playing_ = {};
    speed_ = {1.0f, 1.0f};
    sky_ = wave_ = {};
    codes_ = {};
    stage_ = -1;
    pair_ = false;
    watch_.reset();
    valid_ = false;
}

// One of the family of the enemy that blew up, on the side where it did.
void GalagaBezel::knock_one(int kind, float x, double now) {
    // The game's bosses, butterflies and bees; the guests of its challenging stages.
    const int family = kind == 1 ? Crab : kind == 2 ? Tailed : kind == 3 ? Fly : Scorpion;
    const bool left = x < kW / 2.0f;
    const auto all = pieces();
    // Those near the screen first: the far ones may be out of sight.
    for (const bool near : {true, false}) {
        std::vector<size_t> found;
        for (size_t i = 0; i < all.size(); ++i) {
            const Piece& p = all[i];
            const bool same = p.kind == family || (family == Tailed && p.kind == Family) || (family == Crab && p.kind == Scorpion);
            if (same && (p.squad == 6 || (p.squad < 3) == left) && (!near || (p.squad != 0 && p.squad != 5))) found.push_back(i);
        }
        if (found.empty()) continue;
        int& n = next_[size_t(family) * 2 % 8 + (left ? 0 : 1)];
        hurt_[found[size_t(n++) % found.size()]] = now;
        return;
    }
}

void GalagaBezel::update(const Galaga& g) {
    const uint64_t f = g.frame_count();
    if (valid_ && f != frame_ + 1) reset(); // a state, a rewind
    const bool first = !valid_;
    const double now = double(f);
    frame_ = f;
    valid_ = true;

    const GalagaEvents e = watch_.update(g);
    const bool game = g.game_running();
    if (first) { // in the middle of a game: as if it had been there all along
        playing_.was = playing_.now = game ? 1.0f : 0.0f;
        speed_.was = speed_.now = float(g.last_star_step());
    }
    std::erase_if(flashes_, [&](const Flash& s) { return now - s.at > 60.0; });

    // The enemies that blow up, by the sprites; the pair of fighters.
    const auto places = g.placement();
    int fighters = 0;
    for (size_t i = 0; i < 64; ++i) {
        const auto code = uint8_t(g.peek(uint16_t(0x8B80 + 2 * i)) & 0x7F);
        const float x = 216.0f - float(places.y[i]), y = float(places.x[i]) + 8.0f;
        const bool seen = x > -8.0f && x < kW + 8.0f && y > -8.0f && y < kH + 8.0f;
        if (!first && !g.booting() && seen && code == 0x41 && codes_[i] != 0x41 && codes_[i] >= 0x08) {
            flashes_.push_back({x, y, now});
            knock_one(codes_[i] >> 3, x, now);
        }
        if (game && seen && code < 8 && int(places.x[i]) == 257 && (g.peek(uint16_t(0x8B81 + 2 * i)) & 0x3F) == 9) ++fighters;
        codes_[i] = code;
    }
    const float me = g.fighter_place() ? kW / 2.0f + 104.0f * *g.fighter_place() : kW / 2.0f;
    if (e.shot) {
        shot_ = now;
        shot_x_ = me;
    }
    if (e.death) {
        dead_ = now;
        dead_x_ = me;
    }
    // A fighter won: a bonus, or a captured one that comes back.
    if (e.extra_life || (fighters >= 2 && !pair_ && !first)) extra_ = now;
    pair_ = fighters >= 2;

    // The tractor beam is made of tiles.
    int tiles = 0;
    float bx = 0.0f, by = 0.0f;
    if (!g.booting())
        for (int at = 0x40; at < 0x3C0; ++at)
            if (const int code = g.peek(uint16_t(0x8000 + at)); code >= 0x4E && code < 0x80) {
                ++tiles;
                bx += kW - 8.0f * float((at >> 5) - 2) - 4.0f;
                by += 8.0f * float((at & 31) + 2) + 4.0f;
            }
    if (tiles) {
        beam_x_ = bx / float(tiles);
        beam_y_ = by / float(tiles);
    }
    beam_.follow(tiles ? 1.0f : 0.0f, tiles ? 0.05f : 0.09f);

    // A new stage: all take off, and come back.
    const int stage = game ? g.peek(uint16_t(kStage)) : -1;
    if (!first && stage > 0 && stage != stage_) flight_ = now;
    stage_ = stage;

    // One loops now and then; a squadron, one behind the other, in a challenging stage.
    const auto all = pieces();
    const bool challenge = stage > 0 && stage % 4 == 3;
    const uint64_t each = challenge ? 95 : 150;
    if (f % each == 0 && !flying(now)) {
        const float pick = chance(uint32_t(f), 77u);
        const auto free = [&](size_t i) { return now - loop_[i] > double(kLoopFrames); };
        if (challenge) {
            const int squad = int(pick * 5.999f);
            for (size_t i = 0; i < all.size(); ++i)
                if (all[i].squad == squad && free(i)) loop_[i] = now + 9.0 * rank_[i];
        } else if (const size_t i = size_t(pick * float(all.size() - 1)); free(i)) {
            loop_[i] = now;
        }
    }

    const float angry = fury(now);
    for (size_t k = 0; k < kKinds; ++k) beat_[k].go((1.0 + 0.9 * double(angry) + (flying(now) ? 0.35 : 0.0)) / kPeriods[k]);
    playing_.follow(game ? 1.0f : 0.0f, 0.04f);
    // Between two stages they rush by.
    const float age = since(now, flight_), rush = 15.0f * ramp(10.0f, 70.0f, age) * (1.0f - ramp(150.0f, 260.0f, age));
    speed_.follow(float(g.last_star_step()) + rush, 0.12f);
    sky_.go(double(speed_.now));
    wave_.go(1.0 + 0.9 * double(beam_.now) + 0.10 * double(rush));
}

float GalagaBezel::between(double t) const { return valid_ ? std::clamp(float(t - double(frame_)), 0.0f, 1.0f) : 1.0f; }

bool GalagaBezel::flying(double t) const {
    const float age = since(t, flight_);
    return age > 0.0f && age < kFlightFrames;
}

// The fighter is lost: how furious they are.
float GalagaBezel::fury(double t) const {
    const float age = since(t, dead_);
    return age <= 0.0f || age >= kFuryFrames ? 0.0f : ramp(0.0f, 14.0f, age) * (1.0f - ramp(80.0f, kFuryFrames, age));
}

GalagaBezel::Pose GalagaBezel::pose(size_t which, double t) const {
    const Piece& p = pieces()[which];
    const float u = between(t), side = p.box.x + p.box.w / 2.0f < kWidth / 2.0f ? -1.0f : 1.0f;
    const double ahead = double(chance(uint32_t(which), 1u));
    const float rank = float(rank_[which]), angry = fury(t);
    const float cx = p.box.x + p.box.w / 2.0f, cy = p.box.y + p.box.h / 2.0f;
    Pose out;

    const double beat = beat_[size_t(p.kind)].at(u) + ahead;
    out.beat = {turn(beat), turn(beat * 0.31 + 0.2), turn(beat * 0.63 + 0.5), turn(beat + 0.5)};
    for (float& b : out.beat) b *= 1.0f + 0.5f * angry;

    // It hovers; the squadron opens and closes, as the enemies' formation.
    const float breath = 0.030f * wave(t, 250.0, 0.0);
    const Road& road = kRoads[size_t(p.squad)];
    out.x = 5.0f * wave(t, 230.0, ahead) + (cx - road.x) * breath;
    out.y = 8.0f * wave(t, 171.0, ahead * 1.7) + (cy - kLoopY) * breath * 0.7f;
    out.roll = 0.045f * wave(t, 203.0, ahead * 2.3);

    // A loop, on the spot, a little nearer the eye.
    if (const float s = since(t, loop_[which]) / kLoopFrames; s > 0.0f && s < 1.0f) {
        const float a = kTurnF * smooth(s), r = p.squad == 6 ? 40.0f : 78.0f;
        out.x -= side * r * std::sin(a);
        out.y -= r * (1.0f - std::cos(a));
        out.roll += side * a;
        out.size += 0.16f * std::sin(kTurnF * s / 2.0f);
    }

    // A new stage. Off, up and away...
    if (const float age = since(t, flight_); age > 0.0f && age < kFlightFrames) {
        const float off = (age - 6.0f * rank - 4.0f) / 92.0f;
        const float in = (age - 118.0f - 14.0f * rank - 9.0f * float(p.squad % 3)) / 145.0f;
        if (in <= 0.0f) {
            const float s = std::clamp(off, 0.0f, 1.0f);
            out.y += 46.0f * ramp(0.0f, 0.3f, s) - 2350.0f * s * s * s;
            out.x += road.way * 90.0f * std::sin(kTurnF * 0.5f * s) * s;
            out.roll += road.way * 0.35f * std::sin(kTurnF * 0.5f * s);
            out.size += 0.15f * s;
        } else if (in < 1.0f) {
            // ... and back, one behind the other: up, round a loop, then each to its place.
            float x, y, roll = 0.0f;
            if (p.squad == 6) { // above the screen: straight down to it
                x = cx + 60.0f * std::sin(kTurnF * in) * (1.0f - in);
                y = cy - 640.0f * (1.0f - smooth(in));
            } else {
                constexpr float kUp = 0.42f, kRound = 0.45f;
                if (in < kUp) {
                    x = road.x + road.way * road.radius;
                    y = kFrom + (kLoopY - kFrom) * in / kUp;
                } else {
                    const float a = kTurnF * std::min(1.0f, (in - kUp) / kRound);
                    x = road.x + road.way * road.radius * std::cos(a);
                    y = kLoopY - road.radius * std::sin(a);
                    roll = -road.way * a;
                }
                // Up or down first: those above the screen's corner come from beside it.
                x += (cx - x) * ramp(0.70f, 1.0f, in);
                y += (cy - y) * ramp(0.58f, 0.92f, in);
            }
            const float own = ramp(0.75f, 1.0f, in); // its hovering, again
            out.x = x - cx + out.x * own;
            out.y = y - cy + out.y * own;
            out.roll = roll + out.roll * own;
            out.size -= 0.16f * std::sin(kTurnF * 0.5f * in); // far away: room for all in the loop
        }
    }

    // Knocked back.
    const float hit = since(t, hurt_[which]);
    if (hit > 0.0f && hit < 90.0f) {
        const float push = knock(hit, 4.0f, 14.0f), swing = std::sin(hit * 0.55f) * std::exp(-hit / 18.0f);
        out.x += side * 62.0f * push;
        out.y -= 16.0f * push;
        out.roll += side * 0.42f * swing;
        out.glow = knock(hit, 2.0f, 13.0f);
    }
    // Furious: they lean over the screen and shake.
    out.size += 0.10f * angry;
    out.x += angry * (3.5f * turn(t / 11.0 + ahead) - side * 14.0f);
    out.y += angry * 3.0f * turn(t / 13.0 + ahead);
    out.eyes = std::max({0.28f + 0.16f * wave(t, 140.0, ahead), angry, out.glow, 0.7f * beam_.at(u)});
    return out;
}

std::array<float, 2> GalagaBezel::place(const Piece& p, const Pose& pose, float x, float y) {
    float dx = 0.0f, dy = 0.0f;
    for (int i = p.limb; i < p.limb + p.limbs; ++i) {
        const Limb& l = galaga_pieces::kLimbs[i];
        const float ax = l.to_x - l.x, ay = l.to_y - l.y, size = ax * ax + ay * ay;
        const float px = x - l.x, py = y - l.y, along = (px * ax + py * ay) / size, off = std::abs(px * ay - py * ax) / size;
        if (along <= 0.0f) continue;
        const bool tail = l.kind == 1;
        const float much = (tail ? std::min(along, 1.3f) * ramp(0.0f, 0.4f, along) : ramp(0.0f, 0.42f, along)) * (1.0f - ramp(l.wide * 0.7f, l.wide * 1.5f, off));
        if (much <= 0.0f) continue;
        const float a = l.turn * l.much * pose.beat[size_t(l.kind)] * much, c = std::cos(a), s = std::sin(a);
        dx += px * c - py * s - px;
        dy += px * s + py * c - py;
    }
    const float cx = p.box.x + p.box.w / 2.0f, cy = p.box.y + p.box.h / 2.0f;
    const float c = std::cos(pose.roll) * pose.size, s = std::sin(pose.roll) * pose.size;
    x += dx - cx;
    y += dy - cy;
    return {cx + pose.x + x * c - y * s, cy + pose.y + x * s + y * c};
}

GalagaBezel::Rgb GalagaBezel::trail(float x, float y, double t) const {
    const float u = between(t);
    // Waves that run along them, down to the left.
    const double along = double(x - 1.15f * y) / 1500.0;
    const float run = turn(wave_.at(u) / 210.0 + along + 4.0), crest = std::max(0.0f, run) * std::max(0.0f, run);
    const float angry = fury(t), beam = beam_.at(u), age = since(t, flight_);
    const float fast = age > 0.0f && age < kFlightFrames ? ramp(0.0f, 60.0f, age) * (1.0f - ramp(180.0f, kFlightFrames, age)) : 0.0f;
    // Gold sweeps them once.
    float gold = 0.0f;
    if (const float s = since(t, extra_) / 130.0f; s > 0.0f && s < 1.0f) {
        const float d = (float(along) + 1.4f - 4.2f * (1.0f - s)) / 0.45f;
        gold = std::exp(-d * d);
    }
    Rgb c{0.102f, 0.118f, 0.800f};
    const float bright = (0.82f + 0.40f * crest) * (1.0f + 0.35f * fast);
    c = {c[0] * bright + 0.10f * crest, c[1] * bright + (0.16f + 0.25f * fast) * crest, c[2] * bright};
    const auto mix = [&](const Rgb& to, float much) {
        for (size_t k = 0; k < 3; ++k) c[k] += (to[k] - c[k]) * much;
    };
    mix(scaled({0.10f, 0.72f, 1.0f}, 0.62f + 0.38f * crest), 0.85f * beam);
    mix(scaled({0.82f, 0.04f, 0.04f}, 0.68f + 0.32f * crest), 0.92f * angry);
    mix({1.0f, 0.72f, 0.16f}, 0.95f * gold);
    for (float& v : c) v = std::min(v, 1.0f);
    return c;
}

GalagaBezel::Star GalagaBezel::star(int which, double t) const {
    const auto r = [&](uint32_t k) { return chance(uint32_t(which) + 5000u, k); };
    constexpr Rgb kLights[] = {{0.92f, 0.92f, 0.96f}, {0.95f, 0.18f, 0.14f}, {0.25f, 0.55f, 1.0f}, {1.0f, 0.80f, 0.25f}, {0.35f, 0.95f, 0.45f}, {0.90f, 0.90f, 1.0f}};
    const float near = 0.16f + 0.84f * r(1) * r(1); // most are far away
    const float unit = kGameHigh / kH, u = between(t), speed = speed_.at(u) * near * unit;
    Star s{};
    s.tail = std::abs(speed) > 9.0f ? (speed - std::copysign(9.0f, speed)) * 4.0f : 0.0f;
    s.size = 2.8f + 3.4f * near;
    const double round = double(kHeight) + 200.0;
    double y = std::fmod(double(r(3)) * round + sky_.at(u) * double(near * unit), round);
    if (y < 0.0) y += round;
    s.x = r(2) * kWidth;
    s.y = float(y) - 100.0f;
    const float twinkle = 0.78f + 0.22f * wave(t, 80.0 + 130.0 * double(r(4)), double(r(5)));
    s.light = scaled(kLights[size_t(r(6) * 5.999f)], (0.50f + 0.55f * near) * twinkle);
    return s;
}

float GalagaBezel::big_star(int which, double t) const {
    const double ahead = double(chance(uint32_t(which), 31u)), frames = 150.0 + 170.0 * double(chance(uint32_t(which), 32u));
    const float s = 0.5f + 0.5f * wave(t, frames, ahead);
    return 0.45f + 0.55f * s * s * s;
}

std::vector<BezelLamp> GalagaBezel::lamps(double t) const {
    std::vector<BezelLamp> out;
    const float u = between(t);
    for (const Flash& s : flashes_) {
        const float age = since(t, s.at);
        if (age <= 0.0f || age >= 32.0f) continue;
        const float left = std::min(1.0f, age / 3.0f) * (1.0f - age / 32.0f), hot = std::clamp(1.0f - age / 10.0f, 0.0f, 1.0f);
        const float edge = light_near_edge(s.x, s.y, kW, kH, 10.0f, 120.0f);
        out.push_back({s.x, s.y, scaled({1.0f, 0.62f + 0.3f * hot, 0.30f + 0.55f * hot}, (0.5f + 4.6f * edge) * left), 96.0f, true});
    }
    // The shot, as it leaves.
    if (const float much = knock(since(t, shot_), 2.0f, 6.0f); much > 0.01f) out.push_back({shot_x_, 250.0f, scaled({0.55f, 0.75f, 1.0f}, 0.7f * much), 60.0f, true});
    // The fighter: all of the bezel, then red from both sides.
    if (const float age = since(t, dead_); age > 0.0f && age < 240.0f)
        out.push_back({dead_x_, 264.0f, scaled({1.0f, 0.60f, 0.28f}, 2.2f * std::min(1.0f, age / 4.0f) * std::exp(-age / 28.0f)), 260.0f, false});
    if (const float angry = fury(t); angry > 0.01f)
        for (const float x : {-170.0f, kW + 170.0f}) out.push_back({x, 130.0f, scaled({1.0f, 0.10f, 0.05f}, 0.80f * angry), 170.0f, false});
    if (const float beam = beam_.at(u); beam > 0.01f)
        out.push_back({beam_x_, beam_y_, scaled({0.25f, 0.80f, 1.0f}, beam * (1.45f + 0.30f * wave(t, 40.0, 0.0))), 170.0f, false});
    if (const float age = since(t, extra_); age > 0.0f && age < 130.0f)
        out.push_back({kW / 2.0f, 200.0f, scaled({1.0f, 0.78f, 0.25f}, 1.2f * ramp(0.0f, 25.0f, age) * (1.0f - ramp(60.0f, 130.0f, age))), 260.0f, false});
    return out;
}

} // namespace ae
