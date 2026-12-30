#include "core/galaxian_bezel.h"

#include "core/galaxian_bezel_pieces.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace ae {

namespace {

using B = GalaxianBezel;
namespace P = galaxian_pieces;
constexpr double kTurn = 2.0 * std::numbers::pi, kNever = -1.0e6;
constexpr float kW = float(Galaxian::kScreenWidth), kH = float(Galaxian::kScreenHeight);
constexpr float kUnit = B::kGameHigh / kH;                             // a game pixel
constexpr float kWaveSpeed = 21.0f, kWaveWide = 95.0f, kWaveFrames = 170.0f;
constexpr double kDuskFrames = 170.0, kGameOverFrames = 300.0;         // the sun gone, at least

// Exact however long the game lasts.
float wave(double t, double frames, double ahead) { return float(std::sin((std::fmod(t / frames, 1.0) + ahead) * kTurn)); }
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
float most(const B::Rgb& c) { return std::max({c[0], c[1], c[2]}); }
B::Rgb shown(const B::Rgb& c) { return most(c) > 1.0f ? scaled(c, 1.0f / most(c)) : c; }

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

// The colour of a picture's pixels in a colour set: its hue, as bright as can be.
B::Rgb hue(const Galaxian& g, const uint8_t* pens, int count, int set) {
    B::Rgb sum{};
    for (int i = 0; i < count; ++i)
        if (pens[i]) {
            const uint32_t c = g.colour(set & 7, pens[i]);
            add(sum, {float(c >> 16 & 255), float(c >> 8 & 255), float(c & 255)}, 1.0f / 255.0f);
        }
    const float high = most(sum), low = std::min({sum[0], sum[1], sum[2]});
    if (high <= 0.0f) return {1.0f, 1.0f, 1.0f};
    for (float& v : sum) v = 0.12f + 0.88f * (v - 0.8f * low) / std::max(1e-3f, high - 0.8f * low);
    return sum;
}

bool alien(int code) { return (code >= 0x11 && code <= 0x17) || (code >= 0x29 && code <= 0x2F); }
bool blank(int tile) { return tile == 0x10 || (tile >= 0x2C && tile <= 0x2F); }

std::array<float, 2> to_bezel(float x, float y) { return {B::kGameX + x * B::kGameWide / kW, B::kGameY + y * B::kGameHigh / kH}; }

} // namespace

std::span<const GalaxianBezel::Planet> GalaxianBezel::planets() { return P::kPlanets; }
std::span<const GalaxianBezel::Trail> GalaxianBezel::trails() { return P::kTrails; }

void GalaxianBezel::reset() {
    flashes_.clear();
    flights_.clear();
    waves_.clear();
    last_flight_.assign(trails().size(), kNever);
    codes_.fill(-1);
    sets_.fill(0);
    places_ = {};
    shot_ = dead_ = new_swarm_ = extra_ = wander_ = kNever;
    over_ = cleared_ = false;
    aliens_ = -1;
    speed_ = {1.0f, 1.0f};
    sun_ = {};
    sky_ = spin_ = {};
    watch_.reset();
    valid_ = false;
}

void GalaxianBezel::launch(size_t trail, double at, const Rgb& light, float frames, float much) {
    flights_.push_back({trail, at, frames, much, light});
    last_flight_[trail] = at;
}

size_t GalaxianBezel::free_trail(float x) const {
    const auto all = trails();
    size_t best = 0;
    double least = 1e18;
    for (size_t i = 0; i < all.size(); ++i) {
        const float middle = all[i].line[size_t(kJoints / 2)][0];
        // Those of the other side only when all of this one's are taken.
        const double cost = last_flight_[i] + ((middle > kWidth / 2.0f) != (x > kW / 2.0f) ? 90.0 : 0.0) + 40.0 * double(chance(uint32_t(i), uint32_t(frame_)));
        if (cost < least) least = cost, best = i;
    }
    return best;
}

void GalaxianBezel::update(const Galaxian& g) {
    const uint64_t f = g.frame_count();
    if (valid_ && f != frame_ + 1) reset(); // a state, a rewind
    const bool first = !valid_;
    const double now = double(f);
    frame_ = f;
    valid_ = true;
    if (first) wander_ = now;

    std::erase_if(flashes_, [&](const Flash& s) { return now - s.at > 200.0; });
    std::erase_if(flights_, [&](const Flight& s) { return now - s.at > double(s.frames) * 2.2; });
    std::erase_if(waves_, [&](const Wave& s) { return now - s.at > double(kWaveFrames); });

    const auto places = g.sound_places();
    const bool game = g.game_running();
    const GalaxianEvents e = watch_.update(g);

    int out = 0;
    // The aliens out of the swarm, and those that blow up.
    for (int i = 0; i < 8 && !g.booting(); ++i) {
        const size_t at = size_t(i);
        const uint8_t* s = &g.object_ram()[0x40 + at * 4];
        const int row = int(uint8_t(240 - s[0] + (i < 3 ? 1 : 0))) - Galaxian::kFirstLine, code = s[1] & 0x3F;
        const float x = float(Galaxian::kNativeHeight - 8 - row), y = float(s[3]) + 8.0f;
        const bool here = row > -8 && row < Galaxian::kNativeHeight - 8 && s[3] >= 8 && s[3] < 248;
        out += here && (alien(code) || (code >= 0x1C && code <= 0x1F));
        const int was = codes_[at], set = s[2] & 7;
        if (here && code == 0x1C && was != 0x1C && !first) {
            Rgb c{1.0f, 1.0f, 1.0f};
            bool flagship = false;
            if (alien(was) && std::abs(places_[at][0] - x) < 16.0f && std::abs(places_[at][1] - y) < 16.0f) {
                c = hue(g, g.sprite_pens(was), 256, sets_[at]);
                flagship = was >= 0x29;
            } else {
                // Of the swarm: any tile of its row there.
                const int col = std::clamp(int(y) / 8, Galaxian::kSwarmFirstColumn, Galaxian::kSwarmLastColumn);
                flagship = col <= Galaxian::kSwarmFirstColumn + 1;
                for (int line = 0; line < 32; ++line)
                    if (const int tile = g.cell_code(line * 32 + col); !blank(tile)) {
                        c = hue(g, g.tile_pens(tile), 64, g.column_colour(col));
                        break;
                    }
            }
            flashes_.push_back({x, y, c, flagship ? 1 : 0, now});
            if (flagship) {
                const auto to = to_bezel(x, y);
                waves_.push_back({to[0], to[1], 0.55f, {1.0f, 0.78f, 0.25f}, now});
            }
        }
        // One leaves: a comet, on its side.
        if (here && alien(code) && !alien(was) && y >= 28.0f && y < 130.0f && places.aliens > 0 && !first)
            launch(free_trail(x), now, hue(g, g.sprite_pens(code), 256, set), code >= 0x29 ? 84.0f : 70.0f, 1.0f);
        codes_[at] = here ? code : -1;
        sets_[at] = set;
        places_[at] = {x, y};
    }

    if (e.shot) {
        shot_ = now;
        shot_x_ = g.ship_centre_x();
    }
    if (e.death) {
        dead_ = now;
        over_ = e.last_life;
        const float x = g.ship_centre_x(), y = 226.0f;
        flashes_.push_back({x, y, {1.0f, 0.55f, 0.22f}, 2, now});
        const auto to = to_bezel(x, y);
        waves_.push_back({to[0], to[1], 1.0f, {1.0f, 0.50f, 0.20f}, now});
    }
    if (e.extra_life) {
        extra_ = now;
        for (const float x : {40.0f, 180.0f}) launch(free_trail(x), now, {1.0f, 0.80f, 0.25f}, 80.0f, 1.0f);
    }
    // A new swarm: none was left, there it is. All the comets go, one after the other.
    if (places.aliens == 0 && out == 0) cleared_ = cleared_ || aliens_ > 0;
    if (game && cleared_ && places.aliens >= 20) {
        cleared_ = false;
        new_swarm_ = now;
        static constexpr Rgb kColours[] = {{1.0f, 0.85f, 0.25f}, {1.0f, 0.25f, 0.18f}, {0.75f, 0.35f, 1.0f}, {0.20f, 0.85f, 1.0f}};
        for (size_t i = 0; i < trails().size(); ++i) {
            const size_t n = (i * 7) % trails().size();
            launch(n, now + 5.0 * double(i), kColours[i % 4], 76.0f, 1.0f);
        }
    }
    if (!game && places.aliens == 0) cleared_ = false;
    aliens_ = places.aliens;
    // Calm for long: one goes by, white.
    if (flights_.empty() && now - wander_ > 200.0 + 260.0 * double(chance(uint32_t(f / 64), 5))) {
        launch(free_trail(kW * chance(uint32_t(f), 9)), now, {1.0f, 1.0f, 1.0f}, 96.0f, 0.75f);
        wander_ = now;
    }
    if (!flights_.empty()) wander_ = now;

    // The sun goes out with the ship and comes back with the next one, or a while after the last one.
    const bool dark = now - dead_ < (over_ ? kGameOverFrames : kDuskFrames);
    sun_.follow(dark ? 1.0f : 0.0f, dark ? 0.045f : 0.028f);

    // The stars run as the game's do, and rush by for a new swarm.
    const float rush = knock(since(now, new_swarm_), 24.0f, 50.0f);
    speed_.follow(1.0f + 17.0f * rush, rush > 0.04f ? 0.09f : 0.04f);
    sky_.go(double(speed_.now));
    spin_.go(1.0 + 5.0 * double(rush));
}

float GalaxianBezel::between(double t) const { return float(std::clamp(t - double(frame_), 0.0, 1.0)); }

float GalaxianBezel::eclipse(double t) const { return smooth(sun_.at(between(t))); }

float GalaxianBezel::wave_at(const Wave& w, float x, float y, double t) {
    const float age = since(t, w.at);
    if (age <= 0.0f || age > kWaveFrames) return 0.0f;
    const float far = std::hypot(x - w.x, y - w.y), off = (far - kWaveSpeed * age) / kWaveWide;
    if (std::abs(off) > 3.0f) return 0.0f;
    return std::exp(-off * off) * (1.0f - ramp(90.0f, kWaveFrames, age));
}

std::vector<BezelLamp> GalaxianBezel::lamps(double t) const {
    std::vector<BezelLamp> out;
    for (const Flash& s : flashes_) {
        const float age = since(t, s.at);
        if (age <= 0.0f) continue;
        if (s.kind == 2) {
            const float much = std::min(1.0f, age / 4.0f) * std::exp(-age / 30.0f);
            if (much > 0.01f) out.push_back({s.x, s.y, scaled(s.light, 2.4f * much), 260.0f, false});
        } else {
            // What is near an alien sees it blow up; a flagship, all of the bezel.
            const bool flagship = s.kind == 1;
            const float left = std::min(1.0f, age / 4.0f) * std::max(0.0f, 1.0f - age / (flagship ? 52.0f : 36.0f));
            const float edge = light_near_edge(s.x, s.y, kW, kH, 10.0f, 120.0f);
            if (left > 0.0f) out.push_back({s.x, s.y, scaled(s.light, (flagship ? 1.3f + 1.2f * edge : 1.3f + 1.9f * edge) * left), flagship ? 165.0f : 105.0f, !flagship});
        }
    }
    if (const float much = knock(since(t, shot_), 2.0f, 7.0f); much > 0.01f) out.push_back({shot_x_, 214.0f, scaled({1.0f, 0.95f, 0.55f}, 0.55f * much), 60.0f, true});
    // The sun is gone: a dull red glow stays where the ship was.
    if (const float much = eclipse(t); much > 0.01f) out.push_back({kW / 2.0f, 236.0f, scaled({1.0f, 0.10f, 0.04f}, 0.42f * much), 220.0f, false});
    if (const float much = knock(since(t, extra_), 12.0f, 40.0f); much > 0.01f) out.push_back({kW / 2.0f, 120.0f, scaled({1.0f, 0.80f, 0.25f}, 1.5f * much), 260.0f, false});
    return out;
}

GalaxianBezel::Ball GalaxianBezel::ball(size_t planet, double t, const std::vector<BezelLamp>& lamps) const {
    const Planet& p = planets()[planet];
    const float u = between(t);
    const uint32_t id = uint32_t(planet);
    Ball b{p.x, p.y, p.r, 0.0f, {}};
    // The small ones turn faster; one in five the other way.
    const double frames = (900.0 + 13.0 * double(p.r)) * (0.8 + 0.5 * double(chance(id, 1)));
    double turned = std::fmod(spin_.at(u) / frames * (chance(id, 2) < 0.2f ? -1.0 : 1.0) + double(chance(id, 3)), 1.0);
    b.turned = float(turned < 0.0 ? turned + 1.0 : turned);

    // A wave pushes it away, and it swings back.
    for (const Wave& w : waves_) {
        const float dx = p.x - w.x, dy = p.y - w.y, far = std::max(1.0f, std::hypot(dx, dy)), age = since(t, w.at) - far / kWaveSpeed;
        if (age <= 0.0f) continue;
        const float much = 20.0f * w.force * std::sqrt(40.0f / std::max(20.0f, p.r)) * std::exp(-age / 24.0f) * std::sin(age * 0.16f);
        b.x += much * dx / far;
        b.y += much * dy / far;
        if (const float glow = wave_at(w, p.x, p.y, t); glow > 0.01f) b.lights.push_back({-0.95f * dx / far, -0.95f * dy / far, 0.30f, scaled(w.light, 1.1f * w.force * glow)});
    }

    // The screen is its sun: it sets behind it when the ship is lost, and rises again.
    const float cx = kGameX + kGameWide / 2.0f, cy = kGameY + 0.42f * kGameHigh;
    float sx = cx - p.x, sy = 0.75f * (cy - p.y);
    // Above the screen the light comes a little from the side, as it was drawn.
    if (std::abs(sx) < 700.0f) sx = sx < 0.0f ? sx - 260.0f : sx + 260.0f;
    const float flat = std::max(1.0f, std::hypot(sx, sy)), gone = eclipse(t), down = 0.10f + 1.55f * gone;
    const float power = 1.45f * (1.0f - 0.92f * gone) * (1.0f + 0.03f * wave(t, 240.0, double(chance(id, 4))));
    b.lights.push_back({std::cos(down) * sx / flat, std::cos(down) * sy / flat, -0.10f - 0.85f * gone, {power, power, power}});

    for (const BezelLamp& l : lamps) {
        const auto to = to_bezel(l.x, l.y);
        const float dx = to[0] - p.x, dy = to[1] - p.y, far = std::hypot(dx, dy) + 1.0f, reach = 1.25f * l.reach * kUnit;
        const float half = reach * reach / (reach * reach + far * far), near = l.close ? half * half : half;
        if (near * most(l.light) < 0.02f) continue;
        b.lights.push_back({0.90f * dx / far, 0.90f * dy / far, 0.42f, scaled(l.light, 1.15f * near)});
    }
    return b;
}

GalaxianBezel::Rgb GalaxianBezel::lit(const Ball& b, float x, float y, float z) {
    // The limb shows a little, always.
    const float rim = 1.0f - z, own = 0.36f * rim * rim;
    Rgb out{own, own, own};
    for (const Light& l : b.lights) add(out, l.light, std::max(0.0f, l.x * x + l.y * y + l.z * z));
    return out;
}

GalaxianBezel::Rgb GalaxianBezel::shade(const Ball& b, float x, float y, float z) {
    // Rounder than the dots: the light goes past the edge of the night.
    Rgb out{0.05f, 0.05f, 0.05f};
    for (const Light& l : b.lights) add(out, l.light, 0.115f * std::max(0.0f, 0.45f + 0.55f * (l.x * x + l.y * y + l.z * z)));
    for (float& v : out) v = std::min(v * (0.55f + 0.45f * z), 0.40f);
    return out;
}

std::array<float, GalaxianBezel::kLayers> GalaxianBezel::dots(const Rgb& light) {
    static constexpr float kFrom[kLayers] = {0.03f, 0.16f, 0.28f, 0.40f, 0.52f};
    const float much = most(light);
    std::array<float, kLayers> out{};
    for (int k = 0; k < kLayers; ++k) out[size_t(k)] = ramp(kFrom[k], kFrom[k] + 0.16f, much);
    return out;
}

GalaxianBezel::Rgb GalaxianBezel::ring(size_t planet, float angle, double t, const std::vector<BezelLamp>& lamps) const {
    const Planet& p = planets()[planet];
    const float gone = eclipse(t);
    const float x = p.x + p.ring * std::cos(angle) * std::cos(p.slope), y = p.y + p.ring * std::cos(angle) * std::sin(p.slope);
    const float own = 0.80f * (1.0f - 0.80f * gone);
    Rgb out{own, own, own};
    // A gleam goes round it.
    const float run = float(std::fmod(t / 420.0 + double(chance(uint32_t(planet), 6)), 1.0)) * float(kTurn);
    const float d = std::remainder(angle - run, float(kTurn));
    add(out, {1.0f, 1.0f, 1.0f}, 0.45f * (1.0f - gone) * std::exp(-d * d / 0.10f));
    for (const BezelLamp& l : lamps) {
        const auto to = to_bezel(l.x, l.y);
        const float far = std::hypot(to[0] - x, to[1] - y), reach = 1.25f * l.reach * kUnit, half = reach * reach / (reach * reach + far * far);
        add(out, l.light, 0.9f * (l.close ? half * half : half));
    }
    for (const Wave& w : waves_) add(out, w.light, w.force * wave_at(w, x, y, t));
    return shown(out);
}

std::vector<GalaxianBezel::Comet> GalaxianBezel::comets(double t) const {
    std::vector<Comet> out;
    for (const Flight& f : flights_) {
        const float s = since(t, f.at) / f.frames;
        if (s <= 0.0f || s >= 1.0f) continue;
        // Fast at the foot, it slows down as it climbs.
        const float along = 1.0f - (1.0f - s) * (1.0f - 0.45f * s);
        out.push_back({f.trail, along, f.much * ramp(0.0f, 0.10f, s) * (1.0f - ramp(0.88f, 1.0f, s)), f.light});
    }
    return out;
}

GalaxianBezel::Rgb GalaxianBezel::trail(size_t which, float along, double t) const {
    const float gone = eclipse(t), own = (0.74f + 0.06f * wave(t, 300.0, double(along) * 0.7 + 0.13 * double(which))) * (1.0f - 0.70f * gone);
    Rgb out{own, own, own};
    for (const Flight& f : flights_) {
        if (f.trail != which) continue;
        const float s = since(t, f.at) / f.frames;
        if (s <= 0.0f) continue;
        const float head = s >= 1.0f ? 1.0f + (s - 1.0f) * 0.55f : 1.0f - (1.0f - s) * (1.0f - 0.45f * s), behind = head - along;
        if (behind < -0.02f) continue;
        // White hot at the head, its colour behind it, and it dies out.
        const float much = f.much * ramp(-0.02f, 0.01f, behind) * std::exp(-std::max(0.0f, behind) / 0.42f) * (1.0f - ramp(1.25f, 2.1f, s));
        const float hot = std::exp(-std::max(0.0f, behind) / 0.10f);
        const float left = 1.0f - 0.85f * much; // the drawing's white gives way to it
        for (float& v : out) v *= left;
        add(out, f.light, 1.15f * much);
        add(out, {1.0f, 1.0f, 1.0f}, 0.75f * hot * much);
    }
    const auto& p = trails()[which].line[size_t(std::clamp(along, 0.0f, 1.0f) * float(kJoints - 1))];
    for (const Wave& w : waves_) add(out, w.light, 0.8f * w.force * wave_at(w, p[0], p[1], t));
    for (float& v : out) v = std::min(v, 1.0f);
    return out;
}

GalaxianBezel::Star GalaxianBezel::star(int which, double t) const {
    const auto r = [&](uint32_t k) { return chance(uint32_t(which) + 1000u, k); };
    // Three depths; the far ones gather in clouds, as they were drawn.
    const int depth = which % 40 == 0 ? 2 : which % 4 == 0 ? 1 : 0;
    const float near = depth == 2 ? 0.52f : depth == 1 ? 0.30f : 0.15f, u = between(t), round = kHeight + 120.0f;
    float x = r(2) * kWidth, y = r(3) * round;
    if (depth == 0 && r(8) < 0.62f) {
        const uint32_t cloud = uint32_t(r(9) * 9.0f) + 5000u;
        // Round a line, thicker in its middle.
        const float along = r(2) + r(10) + r(11) - 1.5f, wide = r(12) + r(13) + r(14) - 1.5f, slope = 1.4f * (chance(cloud, 3) - 0.5f);
        x = chance(cloud, 1) * kWidth + 620.0f * along;
        y = chance(cloud, 2) * round + 620.0f * along * slope + 210.0f * wide;
        x = std::fmod(x + kWidth, kWidth);
        y = std::fmod(y + round, round);
    }
    Star s{};
    s.x = x;
    s.y = float(std::fmod(double(y) + sky_.at(u) * double(near * kUnit), double(round))) - 60.0f;
    s.tail = std::max(0.0f, speed_.at(u) - 2.0f) * near * kUnit * 2.2f;
    s.size = (depth == 2 ? 11.0f : depth == 1 ? 7.6f : 5.6f) * (0.78f + 0.65f * r(4) * r(4) * r(4));
    const float gone = eclipse(t), twinkle = 0.86f + 0.14f * wave(t, 90.0 + 130.0 * double(r(5)), double(r(6)));
    const float own = (depth == 0 ? 0.62f + 0.38f * r(7) : 0.80f + 0.20f * r(7)) * twinkle * (1.0f - 0.45f * gone);
    s.light = {own, own, own};
    for (const Wave& w : waves_) {
        const float pass = wave_at(w, s.x, s.y, t);
        if (pass < 0.01f) continue;
        const float dx = s.x - w.x, dy = s.y - w.y, far = std::max(1.0f, std::hypot(dx, dy));
        s.x += 34.0f * w.force * pass * dx / far;
        s.y += 34.0f * w.force * pass * dy / far;
        s.size *= 1.0f + 0.7f * w.force * pass;
        add(s.light, w.light, 1.1f * pass);
    }
    s.light = shown(s.light);
    return s;
}

} // namespace ae
