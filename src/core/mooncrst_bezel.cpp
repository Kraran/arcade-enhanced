#include "core/mooncrst_bezel.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace ae {

namespace {

using B = MoonCrestaBezel;
constexpr B::Kind Fighter = B::Fighter, Lever = B::Lever, Key = B::Key, Cell = B::Cell, Light = B::Light;
constexpr B::Colour White = B::White, Orange = B::Orange, Yellow = B::Yellow, Green = B::Green, Blue = B::Blue;
constexpr B::Piece kPieces[] = {
#include "core/mooncrst_bezel_pieces.h"
};

constexpr double kTurn = 2.0 * std::numbers::pi, kNever = -1.0e6;
constexpr float kPi = std::numbers::pi_v<float>;
constexpr float kW = float(Galaxian::kScreenWidth), kH = float(Galaxian::kScreenHeight);
constexpr float kAlarmFrames = 150.0f, kOverFrames = 420.0f, kBoltFrames = 15.0f, kAimedFrames = 8.0f, kBlastFrames = 40.0f;
constexpr float kRollFrames = 66.0f, kKeyFrames = 16.0f, kDockFrames = 170.0f, kWaveFrames = 110.0f;
constexpr double kAwayFrames = 190.0; // the fighters gone, at least
constexpr float kPaneEnd = 745.0f, kSill = 480.0f; // the left window ends there, and the dashboard begins
constexpr uint16_t kLevel = 0x809B;   // the wave (checked on mouncrst)

// The fighters' guns, as they are drawn, and where their lasers went in the drawing.
constexpr B::Point kGuns[2][2] = {{{808.0f, 171.0f}, {855.0f, 263.0f}}, {{1262.0f, 184.0f}, {1099.0f, 229.0f}}};
constexpr B::Point kAims[2][2] = {{{-20.0f, 561.0f}, {797.0f, 402.0f}}, {{2150.0f, 616.0f}, {954.0f, 399.0f}}};

struct Dial {
    float x, y, rx, ry, slope;
};
constexpr Dial kDialAt[B::kDials] = {{221.0f, 750.5f, 45.0f, 68.0f, -0.10f}, {371.0f, 686.5f, 35.0f, 54.0f, -0.10f}, {1627.0f, 627.0f, 28.5f, 44.0f, 0.08f}};

// Exact however long the game lasts.
float wave(double t, double frames, double ahead) { return float(std::sin((std::fmod(t / frames, 1.0) + ahead) * kTurn)); }
float since(double t, double at) { return float(t - at) + 1.0f; }
float knock(float age, float rise, float fall) { return age <= 0.0f || age > fall * 8.0f ? 0.0f : std::min(1.0f, age / rise) * std::exp(-age / fall); }
float smooth(float u) {
    u = std::clamp(u, 0.0f, 1.0f);
    return u * u * (3.0f - 2.0f * u);
}
// Up then down again over a slot, u 0 to 1 across it.
float swell(float u, float edge) { return std::clamp(std::min(u, 1.0f - u) / edge, 0.0f, 1.0f); }

// Always the same number in [0, 1) for the same two.
float chance(uint32_t a, uint32_t b) {
    uint32_t v = a * 0x9E3779B1u ^ (b + 0x7F4A7C15u) * 0x85EBCA6Bu;
    v = (v ^ v >> 15) * 0xC2B2AE35u;
    v = (v ^ v >> 13) * 0x297A2D39u;
    return float((v ^ v >> 16) >> 8) / 16777216.0f;
}

B::Rgb scaled(B::Rgb c, float much) {
    for (float& v : c) v *= much;
    return c;
}
B::Point mix(const B::Point& a, const B::Point& b, float u) { return {a[0] + (b[0] - a[0]) * u, a[1] + (b[1] - a[1]) * u}; }

// A sprite's hue, as bright as can be.
B::Rgb hue(const Galaxian& g, int shown, int set) {
    B::Rgb sum{};
    const uint8_t* pens = g.sprite_pens(shown);
    for (int i = 0; i < 256; ++i)
        if (pens[i]) {
            const uint32_t c = g.colour(set & 7, pens[i]);
            for (size_t k = 0; k < 3; ++k) sum[k] += float(c >> (16 - 8 * int(k)) & 255);
        }
    const float high = std::max({sum[0], sum[1], sum[2]}), low = 0.8f * std::min({sum[0], sum[1], sum[2]});
    if (high <= 0.0f) return {1.0f, 0.8f, 0.4f};
    for (float& v : sum) v = 0.12f + 0.88f * (v - low) / std::max(1e-3f, high - low);
    return sum;
}

size_t place_of(size_t piece) { // among those of its kind
    size_t first = piece;
    while (first > 0 && kPieces[first - 1].kind == kPieces[piece].kind) --first;
    return piece - first;
}

} // namespace

std::span<const MoonCrestaBezel::Piece> MoonCrestaBezel::pieces() { return kPieces; }

MoonCrestaBezel::Rgb MoonCrestaBezel::rgb(Colour c) {
    switch (c) {
    case Orange: return {1.0f, 0.30f, 0.05f};
    case Yellow: return {1.0f, 0.80f, 0.20f};
    case Green: return {0.35f, 1.0f, 0.25f};
    case Blue: return {0.10f, 0.55f, 1.0f};
    case White: break;
    }
    return {1.0f, 1.0f, 1.0f};
}

void MoonCrestaBezel::reset() {
    shots_.clear();
    flashes_.clear();
    codes_.fill(-1);
    sets_.fill(0);
    keys_.fill(kNever);
    fired_ = kills_ = cells_ = enemies_ = 0;
    level_ = -1;
    cells_from_ = kill_at_ = shot_ = dead_ = docked_ = extra_ = wave_ = kNever;
    over_ = docking_ = false;
    ship_ = death_x_ = 112.0f;
    place_ = way_ = away_ = night_ = thrust_ = heat_ = threat_ = forward_ = dockside_ = {};
    hot_ = 0.0f;
    watch_.reset();
    valid_ = false;
}

void MoonCrestaBezel::look(float left, float top, float right) {
    near_ = top > 90.0f;
    // The side windows end at the frame around the game.
    panes_[0] = {std::max(left, 0.0f), kPaneEnd - std::max(left, 0.0f), top};
    panes_[1] = {std::min(right, kWidth), kWidth - kPaneEnd - std::min(right, kWidth), top};
}

// Where the alien of a shot blows up, over the plain.
MoonCrestaBezel::Point MoonCrestaBezel::spot(const Shot& s) const {
    const float u = chance(s.id, 1), v = chance(s.id, 2);
    if (near_) { // the outer part, beside the fighter
        const Pane& p = panes_[size_t(s.fighter)];
        return {p.place(0.04f + 0.32f * u), p.top + (kSill - p.top) * (0.10f + 0.62f * v)};
    }
    Point at = mix(kGuns[s.fighter][0], kAims[s.fighter][0], 0.40f + 0.42f * u);
    at[1] -= 175.0f * v;
    return at;
}

// An alien goes down in the game: the fighter of its side gets one over the plain.
void MoonCrestaBezel::hit(float x, float y, float size, const Rgb& light) {
    const double now = double(frame_);
    flashes_.push_back({x, y, size, light, now});
    ++kills_;
    const uint32_t id = uint32_t(kills_);
    shots_.push_back({x < kW / 2.0f ? 0 : 1, now, id, true, size, light});
    if (cells_ >= 10) { // all lit: from the start again
        cells_ = 0;
        cells_from_ = now;
    }
    ++cells_;
    kill_at_ = now;
}

void MoonCrestaBezel::update(const Galaxian& g) {
    const uint64_t f = g.frame_count();
    if (valid_ && f != frame_ + 1) reset(); // a state, a rewind
    const bool first = !valid_;
    const double now = double(f);
    frame_ = f;
    valid_ = true;

    std::erase_if(shots_, [&](const Shot& s) { return now - s.at > 60.0; });
    std::erase_if(flashes_, [&](const Flash& s) { return now - s.at > 120.0; });

    const bool game = g.game_running();
    const GalaxianEvents e = watch_.update(g);

    // The aliens, and those that blow up: a comet in four quarters.
    int quarters = 0, comet = -1;
    float qx = 0.0f, qy = 0.0f;
    enemies_ = 0;
    for (size_t i = 0; i < 8; ++i) {
        const uint8_t* s = &g.object_ram()[0x40 + i * 4];
        const int row = int(uint8_t(240 - s[0] + (i < 3 ? 1 : 0))) - Galaxian::kFirstLine, code = s[1] & 0x3F, shown = g.shown_sprite(code);
        const float x = float(Galaxian::kNativeHeight - 8 - row), y = float(s[3]) + 8.0f;
        const bool here = !g.booting() && row > -16 && row < Galaxian::kNativeHeight && s[3] >= 8 && s[3] < 248;
        const int was = codes_[i];
        if (here && code >= 0x20 && code <= 0x2F) ++enemies_;
        if (here && !first && was >= 0) {
            const bool alien = was >= 0x20 && (was < 0x60 || was >= 0x68);
            if (code >= 0x1C && code <= 0x1F && alien) hit(x, y, 1.0f, hue(g, was, sets_[i]));
            if (shown == 0x60) {
                qx += x;
                qy += y;
                ++quarters;
                if (was >= 0x68 && was <= 0x6F) comet = int(i);
            }
        }
        codes_[i] = here ? shown : -1;
        sets_[i] = s[2] & 7;
    }
    if (comet >= 0 && quarters >= 2) hit(qx / float(quarters), qy / float(quarters), 1.5f, {0.85f, 0.45f, 1.0f});

    const float before = ship_;
    ship_ = g.ship_centre_x();
    const float moved = std::abs(ship_ - before) > 8.0f || first ? 0.0f : ship_ - before;
    if (e.shot) {
        shot_ = now;
        const size_t key = size_t(fired_) % keys_.size();
        keys_[key] = now;
        // Each fighter in turn.
        shots_.push_back({fired_ % 2, now, 0, false, 1.0f, {}});
        ++fired_;
        hot_ = std::min(1.0f, hot_ + 0.22f);
    }
    if (e.death) {
        dead_ = now;
        over_ = e.last_life;
        death_x_ = ship_;
    }
    if (e.extra_life) extra_ = now;
    if (g.docked_at() == int64_t(f)) docked_ = now;
    const int level = g.peek(kLevel);
    // A new wave: farther than ever in this game (a new rocket starts at 1 for a moment).
    if (game && level_ >= 0 && level > level_) {
        wave_ = now;
        cells_ = 0;
        cells_from_ = now;
    }
    level_ = game ? std::max(level_, level) : -1;

    int flying = 0, moving = 0;
    for (const auto s : g.rocket_stage_states()) {
        flying += s == Galaxian::RocketStage::InPlay;
        moving += s == Galaxian::RocketStage::Moving;
    }
    docking_ = game && flying > 0 && moving > 0;

    place_.follow(std::clamp((ship_ - 112.0f) / 100.0f, -1.0f, 1.0f), 0.055f);
    way_.follow(std::clamp(moved / 1.5f, -1.0f, 1.0f), 0.09f);
    const double gone = now - dead_;
    away_.follow(gone > 8.0 && gone < (over_ ? kAwayFrames + 110.0 : kAwayFrames) ? 1.0f : 0.0f, gone < 200.0 ? 0.030f : 0.022f);
    night_.follow(gone < (over_ ? 260.0 : 120.0) ? 1.0f : 0.0f, gone < 60.0 ? 0.11f : 0.025f);
    forward_.follow(now - docked_ < 80.0 || now - wave_ < 40.0 ? 1.0f : 0.0f, 0.08f);
    dockside_.follow(docking_ ? 1.0f : 0.0f, 0.04f);

    // The needles: the thrust of its stages, its shots, the aliens there.
    const float on = power(now), shaken = gone < 90.0 ? 0.35f * wave(now, 13.0, 0.0) * float(1.0 - gone / 90.0) : 0.0f;
    hot_ *= 0.985f;
    const float thrust = (game ? 0.16f + 0.20f * float(std::max(1, flying)) : 0.22f) + 0.16f * std::abs(way_.now) + 0.25f * forward_.now;
    thrust_.spring(on * std::clamp(thrust + 0.015f * wave(now, 47.0, 0.0) + shaken, 0.0f, 1.0f), 0.035f, 0.86f);
    heat_.spring(on * std::clamp(0.12f + 0.80f * hot_ - shaken, 0.0f, 1.0f), 0.050f, 0.82f);
    threat_.spring(on * std::clamp(0.10f + 0.115f * float(enemies_) + 0.02f * wave(now, 61.0, 0.3) + shaken, 0.0f, 1.0f), 0.030f, 0.86f);
}

float MoonCrestaBezel::between(double t) const { return float(std::clamp(t - double(frame_) + 1.0, 0.0, 1.0)); }

float MoonCrestaBezel::power(double t) const {
    const float age = since(t, dead_);
    if (!over_ || age < 0.0f || age > kOverFrames) return 1.0f;
    if (age < 130.0f) return 1.0f - 0.92f * std::clamp((age - 70.0f) / 60.0f, 0.0f, 1.0f);
    // Back in three goes.
    if (age < 300.0f) return 0.08f;
    const float u = (age - 300.0f) / 120.0f;
    return 0.08f + 0.92f * std::clamp(u + 0.22f * std::sin(u * 19.0f) * (1.0f - u), 0.0f, 1.0f);
}

MoonCrestaBezel::Point MoonCrestaBezel::drift(float x, float y, double t) const {
    const float u = between(t), side = place_.at(u);
    // The nearer the ground, the more it slides; the sky hardly does.
    const float near = std::clamp((y - kHorizon) / 230.0f, 0.0f, 1.0f), high = std::clamp((kHorizon - y) / 140.0f, 0.0f, 1.0f);
    float dx = -side * (9.0f + 33.0f * near), dy = 3.0f * wave(t, 410.0, 0.0);
    // The clouds roll slowly.
    dx += high * (5.0f * wave(t, 760.0, double(y) / 310.0) + 3.0f * wave(t, 430.0, double(x) / 390.0));
    dy += high * 3.5f * wave(t, 610.0, double(x) / 450.0 + double(y) / 700.0);
    // The cockpit leans into its turns, and shakes when the ship is lost.
    const float lean = 0.011f * way_.at(u) + 0.0025f * wave(t, 530.0, 0.4);
    dx -= lean * (y - kHorizon);
    dy += lean * (x - kWidth / 2.0f);
    if (const float shock = knock(since(t, dead_), 2.0f, 22.0f); shock > 0.01f) {
        dx += 15.0f * shock * wave(t, 9.0, 0.0);
        dy += 10.0f * shock * wave(t, 7.0, 0.3);
    }
    if (const float push = knock(since(t, docked_), 2.0f, 11.0f); push > 0.01f) dy += 9.0f * push * wave(since(t, docked_), 12.0, 0.0);
    return {x + dx, y + dy};
}

MoonCrestaBezel::Rgb MoonCrestaBezel::daylight(double t) const {
    const float dark = smooth(night_.at(between(t)));
    return {1.0f - 0.42f * dark, 1.0f - 0.74f * dark, 1.0f - 0.70f * dark};
}

MoonCrestaBezel::Rgb MoonCrestaBezel::flash(float x, float y, double t) const {
    Rgb sum{};
    for (const Blast& b : blasts(t)) {
        const float far = std::hypot(x - b.x, y - b.y) / (165.0f * b.size / 40.0f), left = 1.0f - b.age;
        const float much = 0.75f * left * left * std::exp(-far * far);
        for (size_t k = 0; k < 3; ++k) sum[k] += much * (0.55f + 0.45f * b.light[k]);
    }
    return sum;
}

// A full turn about its nose: for a docking, a new wave.
float MoonCrestaBezel::roll(int which, double t) const {
    float turned = 0.0f;
    for (const double from : {docked_ + 10.0, wave_}) {
        const float u = (since(t, from) - 14.0f * float(which)) / kRollFrames;
        if (u > 0.0f && u < 1.0f) turned += 2.0f * kPi * smooth(u) * (which ? -1.0f : 1.0f);
    }
    return turned;
}

MoonCrestaBezel::Pose MoonCrestaBezel::fighter(int which, double t) const {
    const Piece& p = kPieces[which];
    const float u = between(t), side = which ? 1.0f : -1.0f;
    const double ahead = which ? 0.37 : 0.0;
    Pose out{p.turn_x, p.turn_y, 0.0f, 1.0f};
    float sway = 1.0f; // of all it does
    if (near_) {
        const Pane& pane = panes_[size_t(which)];
        out.x = pane.place(0.64f);
        out.y = pane.top + 0.35f * (kSill - pane.top);
        out.size = std::clamp(std::abs(pane.wide) * 0.52f, 50.0f, 150.0f) / float(p.w);
        sway = 0.5f;
    }
    out.x += sway * (9.0f * wave(t, 390.0, ahead) + 4.0f * wave(t, 170.0, 2.0 * ahead) + place_.at(u) * (which ? 24.0f : 32.0f));
    out.y += sway * (6.0f * wave(t, 290.0, ahead + 0.2) + 3.0f * wave(t, 130.0, ahead));
    out.turn = 0.035f * wave(t, 390.0, ahead + 0.25) + 0.20f * way_.at(u) + roll(which, t);
    out.size *= 1.0f + 0.025f * wave(t, 470.0, ahead);
    // Closer together while the stages dock.
    out.x -= side * sway * 14.0f * dockside_.at(u);
    // Its guns push it back.
    for (const Shot& s : shots_)
        if (s.fighter == which) out.size *= 1.0f - 0.035f * knock(since(t, s.at), 2.0f, 6.0f);
    // It breaks away: up and out, on its wing.
    if (const float far = away_.at(u); far > 0.001f) {
        const float go = far * far;
        out.x += side * 210.0f * go;
        out.y -= 330.0f * go;
        out.turn += side * 0.95f * std::min(1.0f, 1.6f * far) * (away_.now >= away_.was ? 1.0f : -0.45f);
        out.size *= 1.0f + 0.30f * go;
    }
    return out;
}

std::vector<MoonCrestaBezel::Bolt> MoonCrestaBezel::bolts(double t) const {
    std::vector<Bolt> out;
    for (const Shot& s : shots_) {
        const float age = since(t, s.at), lasts = s.aimed ? kAimedFrames : kBoltFrames;
        if (age <= 0.0f || age > 1.4f * lasts) continue;
        const Pose p = fighter(s.fighter, t);
        if (away_.at(between(t)) > 0.35f) continue;
        const Piece& it = kPieces[s.fighter];
        const float c = std::cos(p.turn) * p.size, n = std::sin(p.turn) * p.size;
        for (size_t gun = 0; gun < (s.aimed ? 1u : 2u); ++gun) {
            const float gx = kGuns[s.fighter][gun][0] - it.turn_x, gy = kGuns[s.fighter][gun][1] - it.turn_y;
            const Point from{p.x + gx * c - gy * n, p.y + gx * n + gy * c};
            Point to = kAims[s.fighter][gun];
            if (s.aimed) {
                const Point at = spot(s);
                to = drift(at[0], at[1], t);
            } else if (near_) { // as they were drawn: one far to the side, the other down
                const float side = s.fighter ? 1.0f : -1.0f;
                to = gun ? Point{from[0] - 0.10f * side * std::abs(panes_[0].wide), kSill + 90.0f} : Point{panes_[size_t(s.fighter)].place(-0.25f), kSill + 20.0f};
            }
            // Nearer, it is larger and faster.
            const auto along = [&](float u) { return std::clamp(u, 0.0f, 1.0f) * (0.6f + 0.4f * std::clamp(u, 0.0f, 1.0f)); };
            const float head = along(age / lasts), tail = along(age / lasts - 0.40f);
            if (head - tail < 0.002f) continue;
            const float grown = (s.aimed ? 4.0f : 8.0f) * (near_ ? 0.45f : 1.0f);
            out.push_back({mix(from, to, tail), mix(from, to, head), 3.6f + grown * tail, 3.6f + grown * head});
        }
    }
    return out;
}

std::vector<MoonCrestaBezel::Blast> MoonCrestaBezel::blasts(double t) const {
    std::vector<Blast> out;
    for (const Shot& s : shots_) {
        if (!s.aimed) continue;
        const float age = (since(t, s.at) - kAimedFrames) / kBlastFrames;
        if (age <= 0.0f || age >= 1.0f) continue;
        const Point where = spot(s), at = drift(where[0], where[1], t);
        const uint32_t seed = s.id * 31u;
        const float near = std::clamp((where[1] - 150.0f) / 300.0f, 0.0f, 1.0f), large = near_ ? 0.17f * std::abs(panes_[0].wide) : 40.0f + 26.0f * near;
        out.push_back({at[0], at[1], (large + 8.0f * chance(seed, 3)) * std::sqrt(s.size), age, s.light, seed});
    }
    return out;
}

std::vector<BezelLamp> MoonCrestaBezel::lamps(double t) const {
    std::vector<BezelLamp> out;
    // What is near an alien sees it blow up.
    for (const Flash& s : flashes_) {
        const float age = since(t, s.at), left = std::min(1.0f, age / 4.0f) * std::max(0.0f, 1.0f - age / 40.0f);
        if (age <= 0.0f || left <= 0.0f) continue;
        const float edge = light_near_edge(s.x, s.y, kW, kH, 10.0f, 110.0f);
        out.push_back({s.x, s.y, scaled(s.light, (1.0f + 1.9f * edge) * s.size * left), 100.0f * s.size, true});
    }
    if (const float much = knock(since(t, shot_), 2.0f, 7.0f); much > 0.01f) out.push_back({ship_, 200.0f, scaled({0.55f, 0.90f, 1.0f}, 0.50f * much), 60.0f, true});
    if (const float age = since(t, dead_); age > 0.0f && age < kAlarmFrames) {
        if (const float much = std::min(1.0f, age / 4.0f) * std::exp(-age / 22.0f); much > 0.01f) out.push_back({death_x_, 216.0f, scaled({1.0f, 0.62f, 0.28f}, 2.6f * much), 230.0f, false});
        // The alarm: a red light over the whole cockpit, that beats.
        const float beat = 0.5f + 0.5f * wave(double(age), 26.0, -0.25), much = 0.62f * beat * std::min(1.0f, (kAlarmFrames - age) / 30.0f);
        for (const float x : {-70.0f, kW + 70.0f}) out.push_back({x, kH / 2.0f, {much, 0.05f * much, 0.03f * much}, 210.0f, false});
    }
    if (const float much = knock(since(t, docked_), 3.0f, 34.0f); much > 0.01f) out.push_back({ship_, 190.0f, scaled({0.45f, 1.0f, 0.75f}, 1.7f * much), 210.0f, false});
    if (const float much = knock(since(t, extra_), 12.0f, 40.0f); much > 0.01f) out.push_back({kW / 2.0f, 120.0f, scaled({1.0f, 0.80f, 0.25f}, 1.5f * much), 230.0f, false});
    return out;
}

float MoonCrestaBezel::pressed(size_t i, double t) const {
    if (kPieces[i].kind != Key) return 0.0f;
    const float age = since(t, keys_[place_of(i) % keys_.size()]);
    if (age <= 0.0f || age >= kKeyFrames) return 0.0f;
    return std::min(1.0f, age / 2.5f) * std::min(1.0f, (kKeyFrames - age) / 7.0f);
}

float MoonCrestaBezel::pushed(size_t i, double t) const {
    if (kPieces[i].kind != Lever) return 0.0f;
    // To turn, one goes forward and the other back; both forward to dock.
    const float u = between(t), side = place_of(i) ? -1.0f : 1.0f, all = forward_.at(u);
    const float shaken = 3.0f * knock(since(t, dead_), 2.0f, 26.0f) * wave(t, 8.0, 0.4 * double(side));
    return std::clamp(-13.0f * all - 11.0f * side * way_.at(u) * (1.0f - all) + 0.8f * wave(t, 230.0, 0.25 * double(side)) + shaken, -14.0f, 11.0f) * (0.3f + 0.7f * power(t));
}

MoonCrestaBezel::Needle MoonCrestaBezel::needle(int dial, double t) const {
    const Dial& d = kDialAt[dial];
    const Soft& what = dial == 0 ? thrust_ : dial == 1 ? heat_ : threat_;
    // From its foot on the left, over the top, to the right.
    const float a = kPi * (0.72f + 1.52f * std::clamp(what.at(between(t)), -0.04f, 1.05f));
    const float x = d.rx * 0.84f * std::cos(a), y = d.ry * 0.84f * std::sin(a);
    return {{d.x, d.y}, {d.x + x, d.y + y + d.slope * x}};
}

float MoonCrestaBezel::lit(size_t i, double t) const {
    const Piece& p = kPieces[i];
    const uint32_t id = uint32_t(i) + 1;
    const float on = power(t);
    if (p.kind == Key) return 1.0f + 0.55f * pressed(i, t);
    float v = 0.0f;
    if (p.kind == Cell) {
        const size_t n = place_of(i);
        v = 0.10f;
        if (int(n) < cells_) {
            v = 1.0f;
            if (int(n) == cells_ - 1) v += 0.9f * knock(since(t, kill_at_), 2.0f, 12.0f);
        }
        // They were all lit, or the wave is over: they go out one by one.
        if (const float left = 1.0f - (since(t, cells_from_) - 3.0f * float(n)) / 14.0f; left > 0.0f) v = std::max(v, std::min(1.3f, 1.3f * left));
        const float age = since(t, keys_[n % keys_.size()]);
        if (age > 0.0f && age < 24.0f) v = std::max(v, 0.75f * (1.0f - age / 24.0f));
    } else if (p.kind == Light) {
        // Its own life: on most of the time.
        const double lasts = 130.0 + 260.0 * double(chance(id, 1)), at = t / lasts + double(chance(id, 2)), slot = std::floor(at);
        const bool off = chance(id, uint32_t(int64_t(slot)) + 3) < 0.38f;
        v = off ? 1.0f - 0.92f * swell(float(at - slot), 0.06f) : 1.0f;
        // A hit: a few answer.
        if (const float left = 1.0f - since(t, kill_at_) / 34.0f; left > 0.0f && left < 1.0f && chance(id, uint32_t(int64_t(kill_at_))) < 0.30f) v = std::max(v, 1.0f + 0.8f * left);
    }
    // While the stages dock, the green ones run in turn.
    if (p.colour == Green) {
        const float much = dockside_.at(between(t)), run = 0.5f + 0.5f * wave(t, 60.0, -double(p.x) / 260.0);
        v += (0.15f + 1.35f * run * run - v) * much;
    }
    if (const float age = since(t, dead_); age > 0.0f && age < kAlarmFrames) {
        const float beat = 0.5f + 0.5f * wave(double(age), 26.0, -0.25), much = std::min(1.0f, (kAlarmFrames - age) / 30.0f);
        v += ((p.colour == Orange ? 1.7f * beat : 0.05f) - v) * much;
    }
    // A wave of light from the screen: a docking, a bonus ship, a new wave.
    const float far = std::abs(p.turn_x - kWidth / 2.0f) - 270.0f;
    const auto runs = [&](double from, float strong) {
        const float age = since(t, from);
        if (age <= 0.0f || age > kDockFrames) return;
        for (const float again : {0.0f, 45.0f}) {
            const float behind = (age - again) * 14.0f - far;
            if (behind > 0.0f) v = std::max(v, strong * std::max(0.0f, 1.0f - behind / 420.0f));
        }
    };
    runs(docked_, 1.9f);
    runs(extra_, 1.7f);
    if (since(t, wave_) < kWaveFrames) runs(wave_, 1.35f);
    return std::clamp(v, 0.0f, 2.0f) * on;
}

} // namespace ae
