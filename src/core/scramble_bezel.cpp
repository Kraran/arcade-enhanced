#include "core/scramble_bezel.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace ae {

namespace {

using B = ScrambleBezel;
using Kind = Scramble::Blast::Kind;
constexpr double kTurn = 2.0 * std::numbers::pi, kNever = -1.0e6;
constexpr float kW = float(Scramble::kScreenWidth), kH = float(Scramble::kScreenHeight);
constexpr float kSurge = 170.0f, kAgony = 130.0f, kLastAgony = 230.0f, kJoy = 420.0f, kTune = 330.0f, kBurst = 90.0f;
constexpr float kBetweenSalvos = 45.0f; // frames, at least

constexpr B::Patch kPatches[] = {
    {0.0f, 120.0f, 1860.0f, 1360.0f, 62, 45},     // the rocket of the seven heads
    {1920.0f, 100.0f, 1540.0f, 780.0f, 44, 22},   // the big ship and the little one
    {0.0f, 1720.0f, 1600.0f, 1299.0f, 64, 52},    // the tentacles
    {4300.0f, 1140.0f, 500.0f, 480.0f, 25, 24},   // the green one's gun
    {3980.0f, 2120.0f, 1400.0f, 899.0f, 56, 36},  // the flute player
    {5300.0f, 1120.0f, 1400.0f, 720.0f, 56, 29},  // the soldiers
};

// The seven heads, from the one in front: left, top, right, bottom.
constexpr float kHead[B::kHeads][4] = {{1480, 226, 1734, 536}, {1310, 336, 1550, 660}, {1134, 472, 1370, 784}, {948, 640, 1184, 952}, {750, 744, 982, 1058}, {574, 868, 786, 1160}, {410, 1006, 610, 1246}};

// The soldiers' guns: their end and which way, then what kicks: its middle, its reach.
struct Gun {
    float x, y, dx, dy, mx, my, rx, ry;
};
constexpr Gun kGun[B::kGuns] = {
    {6070.0f, 1582.0f, 0.905f, 0.425f, 5760.0f, 1450.0f, 330.0f, 260.0f},
    {6032.0f, 1662.0f, -1.0f, 0.03f, 6320.0f, 1665.0f, 290.0f, 165.0f},
    {6300.0f, 1464.0f, 0.90f, 0.43f, 6050.0f, 1370.0f, 260.0f, 170.0f},
};

// The tentacles that end free: near their end, which way they go, how far.
struct Tip {
    float x, y, reach, dx, dy;
    double ahead;
};
constexpr Tip kTips[] = {
    {1230.0f, 2100.0f, 160.0f, 0.4f, -1.0f, 0.0},  {960.0f, 2110.0f, 170.0f, 0.1f, 1.0f, 0.3},
    {890.0f, 2210.0f, 120.0f, 1.0f, -0.3f, 0.6},   {1440.0f, 2470.0f, 150.0f, 0.5f, -0.9f, 0.15},
    {1180.0f, 2450.0f, 160.0f, 0.1f, 0.9f, 0.45},  {1450.0f, 2700.0f, 140.0f, 1.0f, 0.2f, 0.7},
    {1420.0f, 2880.0f, 120.0f, 0.7f, -0.7f, 0.25}, {700.0f, 1950.0f, 130.0f, 0.8f, -0.6f, 0.5},
    {420.0f, 1830.0f, 100.0f, 0.5f, -0.9f, 0.8},   {240.0f, 1880.0f, 150.0f, -0.3f, -0.9f, 0.1},
    {1130.0f, 2320.0f, 150.0f, 0.3f, -1.0f, 0.9},
};

// Exact however long the game lasts.
float wave(double t, double frames, double ahead) { return float(std::sin((std::fmod(t / frames, 1.0) + ahead) * kTurn)); }
float since(double t, double at) { return float(t - at) + 1.0f; }
// A quick rise, then a slow fall.
float knock(float age, float rise, float fall) { return age <= 0.0f || age > fall * 8.0f ? 0.0f : std::min(1.0f, age / rise) * std::exp(-age / fall); }
template <class L> float knocks(const L& all, double t, float rise, float fall) {
    float most = 0.0f;
    for (const double at : all.at) most = std::max(most, knock(since(t, at), rise, fall));
    return most;
}
float smooth(float u) {
    u = std::clamp(u, 0.0f, 1.0f);
    return u * u * (3.0f - 2.0f * u);
}
// Up in `rise` frames, down again at the end.
float spell(float age, float rise, float fall, float all) { return age <= 0.0f || age >= all ? 0.0f : smooth(age / rise) * smooth((all - age) / fall); }

B::Rgb scaled(B::Rgb c, float much) {
    for (float& v : c) v *= much;
    return c;
}

} // namespace

std::span<const B::Patch> ScrambleBezel::patches() { return kPatches; }

void ScrambleBezel::reset() {
    bursts_.clear();
    for (auto& s : shots_) s.clear();
    sector_ = dead_ = base_ = bonus_ = tank_ = fired_ = kNever;
    last_ = false;
    fuel_ = {1.0f, 1.0f};
    shown_ = low_ = {};
    next_gun_ = 0;
    valid_ = false;
}

void ScrambleBezel::fire(double now) {
    if (now - fired_ < double(kBetweenSalvos)) return;
    fired_ = now;
    ++salvos_;
    shots_[size_t(next_gun_)].add(now);
    shots_[size_t(kGuns)].add(now);
    next_gun_ = (next_gun_ + 1) % kGuns;
}

void ScrambleBezel::update(const Scramble& s) {
    const uint64_t f = s.frame_count();
    if (valid_ && f != frame_ + 1) reset(); // a state, a rewind
    const bool first = !valid_;
    const double now = double(f);
    frame_ = f;
    valid_ = true;

    const bool game = s.game_running();
    std::erase_if(bursts_, [&](const Burst& b) { return now - b.born > double(kBurst); });
    bool prey = false;
    for (const Scramble::Blast& b : s.blasts()) {
        if (b.kind != Kind::Bomb && bursts_.size() < 16) bursts_.push_back({b.x, b.y, b.kind, now});
        prey = prey || b.kind == Kind::Flyer || b.kind == Kind::Mystery;
    }
    if (game) {
        const Scramble::Events& e = s.events();
        if (prey && !e.death && !s.ship_wrecked()) fire(now); // not for what the ship crashes into
        if (e.sector) sector_ = now, ++surges_;
        if (e.tanks) tank_ = now;
        if (e.base) base_ = now;
        if (e.extra_life) bonus_ = now;
        if (e.death) dead_ = now, last_ = e.last_life;
        // The base destroyed: all of them, in turn.
        if (now - base_ < double(kJoy) - 120.0) fire(now);
    }
    // The tank empties slowly, and fills in a moment.
    const float fuel = float(s.peek(kFuel)) / 255.0f;
    const bool flying = game && s.peek(0x400A) >= 5;
    if (flying) fuel_.follow(fuel, first ? 1.0f : 0.12f);
    else fuel_.follow(1.0f, 0.03f);
    shown_.follow(game ? 1.0f : 0.0f, 0.04f);
    low_.follow(flying && s.peek(0x4380) && !s.ship_wrecked() && s.peek(kFuel) <= kLowFuel ? 1.0f : 0.0f, 0.10f);
}

float ScrambleBezel::between(double t) const { return float(std::clamp(t - double(frame_) + 1.0, 0.0, 1.0)); }
float ScrambleBezel::surge(double t) const { return std::max(spell(since(t, sector_), 26.0f, 80.0f, kSurge), 0.8f * spell(since(t, base_), 26.0f, 120.0f, kJoy)); }
float ScrambleBezel::agony(double t) const {
    const float all = last_ ? kLastAgony : kAgony;
    return spell(since(t, dead_), 10.0f, 60.0f, all);
}
float ScrambleBezel::joy(double t) const { return spell(since(t, base_), 12.0f, 90.0f, kJoy); }

float ScrambleBezel::light(double t) const { return kDim * (1.0f - (last_ ? 0.45f : 0.32f) * agony(t)); }

ScrambleBezel::Gauge ScrambleBezel::gauge(double t) const {
    const float u = between(t);
    // Under twice a second.
    const float beat = 0.5f + 0.5f * wave(t, 34.0, 0.0);
    return {std::clamp(fuel_.at(u), 0.0f, 1.0f), shown_.at(u), low_.at(u) * beat, knock(since(t, tank_), 4.0f, 22.0f)};
}

std::array<ScrambleBezel::Eye, 2> ScrambleBezel::eyes(int head, double t) const {
    const auto& h = kHead[size_t(head)];
    const float w = h[2] - h[0], high = h[3] - h[1];
    // The red light goes from the one in front to the last.
    const float much = std::min(1.0f, agony(t) * (0.75f + 0.25f * wave(t, 40.0, -0.08 * double(head))) + 0.8f * gauge(t).alarm + 0.6f * surge(t));
    std::array<Eye, 2> out{Eye{h[0] + 0.66f * w, h[1] + 0.52f * high, 0.10f * w, much}, Eye{h[0] + 0.94f * w, h[1] + 0.53f * high, 0.06f * w, 0.8f * much}};
    if (much > 0.01f) {
        const auto p = pulls(t);
        for (Eye& e : out) {
            const auto to = moved(p, e.x, e.y);
            e.x = to[0];
            e.y = to[1];
        }
    }
    return out;
}

ScrambleBezel::Muzzle ScrambleBezel::muzzle(int gun, double t) const {
    const Gun& g = kGun[size_t(gun)];
    const float much = knocks(shots_[size_t(gun)], t, 1.5f, 7.0f);
    Muzzle m{g.x, g.y, g.dx, g.dy, much > 0.02f ? much : 0.0f};
    if (m.much > 0.0f) {
        const auto to = moved(pulls(t), g.x, g.y);
        m.x = to[0];
        m.y = to[1];
    }
    return m;
}

std::vector<ScrambleBezel::Note> ScrambleBezel::notes(double t) const {
    std::vector<Note> out;
    const float age = since(t, bonus_);
    if (age <= 0.0f || age > kTune) return out;
    constexpr float kLife = 130.0f, kApart = 32.0f;
    for (int i = 0; float(i) * kApart + kLife <= kTune; ++i) {
        const float a = age - float(i) * kApart;
        if (a <= 0.0f || a >= kLife) continue;
        const float u = a / kLife, way = float(i % 3) - 1.0f;
        out.push_back({4530.0f + 46.0f * way + 34.0f * std::sin(u * 7.0f + float(i)), 2540.0f - 560.0f * u, 0.22f * std::sin(u * 9.0f + float(i)), smooth(u / 0.12f) * smooth((1.0f - u) / 0.35f), i});
    }
    return out;
}

std::vector<BezelLamp> ScrambleBezel::lamps(double t) const {
    std::vector<BezelLamp> out;
    for (const Burst& b : bursts_) {
        const float age = since(t, b.born), left = knock(age, 3.0f, b.kind == Kind::Ship || b.kind == Kind::Base ? 26.0f : 13.0f);
        if (left < 0.01f) continue;
        const Rgb c{1.0f, 0.62f, 0.25f};
        const float x = b.x - (b.kind == Kind::Ship ? 0.0f : age); // the ground goes by
        const float near = light_near_edge(x, b.y, kW, kH, 9.0f, 100.0f);
        if (near > 0.01f) out.push_back({x, b.y, scaled(c, (b.kind == Kind::Tank ? 4.2f : 3.2f) * near * left), 78.0f, true});
        // Those two light all of it.
        if (b.kind == Kind::Ship || b.kind == Kind::Base) out.push_back({x, b.y, scaled({1.0f, 0.60f, 0.30f}, 1.7f * left), 190.0f, false});
    }
    // A ship lost: a dark red at the sides.
    if (const float much = agony(t); much > 0.01f)
        for (const float x : {-200.0f, kW + 200.0f}) out.push_back({x, 0.6f * kH, scaled({1.0f, 0.10f, 0.06f}, 0.55f * much), 170.0f, false});
    // The soldiers' shots, on themselves.
    for (int i = 0; i < kGuns; ++i)
        if (const float much = knocks(shots_[size_t(i)], t, 1.5f, 6.0f); much > 0.02f)
            out.push_back({(kGun[i].x - kGameX) * kW / kGameWide, (kGun[i].y - kGameY) * kH / kGameHigh, scaled({1.0f, 0.75f, 0.35f}, 1.5f * much), 44.0f, true});
    return out;
}

ScrambleBezel::Rgb ScrambleBezel::glow(float x, float y, double t) const {
    Rgb out{};
    const auto add = [&](const Rgb& c, float much) {
        for (size_t k = 0; k < 3; ++k) out[k] += c[k] * much;
    };
    // The fire of the rocket.
    if (const float much = surge(t); much > 0.01f) {
        const float far = std::hypot((x - 620.0f) / 900.0f, (y - 640.0f) / 560.0f);
        add({1.0f, 0.70f, 0.35f}, 0.65f * much * smooth(1.5f - 1.3f * far) * (0.85f + 0.15f * wave(t, 26.0, double(x) / 900.0)));
    }
    // The base destroyed: gold runs from the screen to both ends, three times.
    if (const float age = since(t, base_); age > 0.0f && age < kJoy) {
        const float far = std::max(0.0f, std::fabs(x - (kGameX + kGameWide / 2.0f)) - kGameWide / 2.0f);
        for (const float from : {0.0f, 100.0f, 200.0f}) {
            const float at = (far - (age - from) * 34.0f) / 420.0f;
            if (age > from) add({1.0f, 0.82f, 0.35f}, 0.75f * std::exp(-at * at));
        }
        add({1.0f, 0.82f, 0.35f}, 0.18f * joy(t));
    }
    // No more than can be shown, its colour kept.
    if (const float most = std::max({out[0], out[1], out[2]}); most > 1.0f) return scaled(out, 1.0f / most);
    return out;
}

std::vector<ScrambleBezel::Pull> ScrambleBezel::pulls(double t) const {
    std::vector<Pull> out;
    // The engines pull: the ships go to the right, the rocket up its slope.
    if (const float much = surge(t); much > 0.001f) {
        const float shake = much * wave(t, 7.0, 0.0), sway = much * wave(t, 58.0, 0.0);
        out.push_back({2960.0f, 366.0f, 500.0f, 218.0f, 0.40f, 30.0f * much + 5.0f * sway, -7.0f * much + 2.0f * shake, 0.03f * much, 0.0f});
        out.push_back({2220.0f, 655.0f, 250.0f, 205.0f, 0.45f, 18.0f * much, 11.0f * much + 2.0f * shake, 0.03f * much, 0.0f});
        out.push_back({870.0f, 790.0f, 850.0f, 640.0f, 0.45f, 32.0f * much + 6.0f * sway, -18.0f * much + 2.5f * shake, 0.0f, 0.0f});
    }
    if (const float much = agony(t); much > 0.001f) {
        // They laugh: the jaws, one after the other.
        for (int i = 0; i < kHeads; ++i) {
            const auto& h = kHead[size_t(i)];
            const float w = h[2] - h[0], high = h[3] - h[1], ha = much * (0.5f + 0.5f * wave(t, 21.0, -0.09 * double(i)));
            out.push_back({h[0] + 0.72f * w, h[1] + 0.90f * high, 0.36f * w, 0.26f * high, 0.25f, 0.0f, 0.075f * high * ha, 0.0f, 0.0f});
            out.push_back({h[0] + 0.50f * w, h[1] + 0.36f * high, 0.52f * w, 0.42f * high, 0.35f, 0.0f, -0.03f * high * ha, 0.0f, 0.0f});
        }
        for (const Tip& p : kTips) {
            const float a = much * (0.75f * wave(t, 74.0, p.ahead) + 0.25f * wave(t, 41.0, p.ahead * 2.0));
            out.push_back({p.x, p.y, p.reach, p.reach, 0.30f, 0.20f * p.reach * p.dx * a, 0.20f * p.reach * p.dy * a, 0.0f, 0.16f * a});
        }
    }
    // The guns kick.
    for (int i = 0; i < kGuns; ++i)
        if (const float kick = knocks(shots_[size_t(i)], t, 2.0f, 7.0f); kick > 0.005f)
            out.push_back({kGun[i].mx, kGun[i].my, kGun[i].rx, kGun[i].ry, 0.50f, -26.0f * kGun[i].dx * kick, -26.0f * kGun[i].dy * kick - 5.0f * kick, 0.0f, 0.0f});
    if (const float kick = knocks(shots_[size_t(kGuns)], t, 2.0f, 8.0f); kick > 0.005f) out.push_back({4545.0f, 1385.0f, 235.0f, 215.0f, 0.45f, 20.0f * kick, 11.0f * kick, 0.0f, 0.02f * kick});
    // The flute player: her head goes with the tune, her fingers on the flute.
    if (const float much = spell(since(t, bonus_), 24.0f, 60.0f, kTune); much > 0.001f) {
        const float sway = much * wave(t, 88.0, 0.0);
        out.push_back({4900.0f, 2430.0f, 460.0f, 300.0f, 0.45f, 11.0f * sway, 7.0f * much * wave(t, 44.0, 0.1), 0.0f, 0.035f * sway});
        out.push_back({4240.0f, 2764.0f, 62.0f, 62.0f, 0.35f, 0.0f, 9.0f * much * wave(t, 26.0, 0.0), 0.0f, 0.0f});
        out.push_back({4310.0f, 2710.0f, 66.0f, 62.0f, 0.35f, 0.0f, 9.0f * much * wave(t, 31.0, 0.4), 0.0f, 0.0f});
    }
    return out;
}

std::array<float, 2> ScrambleBezel::moved(const std::vector<Pull>& pulls, float x, float y) {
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
