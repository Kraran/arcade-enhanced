#include "core/astdelux_bezel.h"

#include "core/astdelux_bezel_pieces.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace ae {

namespace {

using A = AsteroidsDeluxe;
using B = AstdeluxBezel;
constexpr double kTurn = 2.0 * std::numbers::pi, kNever = -1.0e6;
constexpr float kAlarmFrames = 150.0f, kOverFrames = 420.0f, kBoltFrames = 13.0f, kPulse = 62.0f; // a pulse: pixels a frame
constexpr float kIgnition = 26.0f, kClimb = 74.0f, kReload = 90.0f; // of a launch
constexpr B::Rgb kCyan{0.45f, 0.90f, 1.0f}, kAmber{1.0f, 0.62f, 0.22f}, kGreen{0.42f, 1.0f, 0.48f}, kPink{1.0f, 0.35f, 0.94f}, kRed{1.0f, 0.12f, 0.06f}, kOrange{1.0f, 0.31f, 0.0f};

// Exact however long the game lasts.
float wave(double t, double frames, double ahead) { return float(std::sin((std::fmod(t / frames, 1.0) + ahead) * kTurn)); }
float since(double t, double at) { return float(t - at) + 1.0f; }
float knock(float age, float rise, float fall) { return age <= 0.0f || age > fall * 8.0f ? 0.0f : std::min(1.0f, age / rise) * std::exp(-age / fall); }
float smooth(float u) {
    u = std::clamp(u, 0.0f, 1.0f);
    return u * u * (3.0f - 2.0f * u);
}
float bell(float far, float half) { return std::exp(-(far * far) / (half * half)); }

// Always the same number in [0, 1) for the same two.
float chance(uint32_t a, uint32_t b) {
    uint32_t v = a * 0x9E3779B1u ^ (b + 0x7F4A7C15u) * 0x85EBCA6Bu;
    v = (v ^ v >> 15) * 0xC2B2AE35u;
    v = (v ^ v >> 13) * 0x297A2D39u;
    return float((v ^ v >> 16) >> 8) / 16777216.0f;
}

void add(B::Rgb& to, const B::Rgb& c, float much) {
    for (size_t k = 0; k < 3; ++k) to[k] += c[k] * much;
}

} // namespace

std::span<const AstdeluxBezel::Piece> AstdeluxBezel::pieces() { return astdelux_pieces::kPieces; }
std::span<const AstdeluxBezel::Star> AstdeluxBezel::stars() { return astdelux_pieces::kStars; }
const AstdeluxBezel::Sign& AstdeluxBezel::sign(int i) { return astdelux_pieces::kSigns[i]; }

void AstdeluxBezel::reset() {
    hits_seen_.clear();
    shots_.clear();
    beat_at_.clear();
    glows_.clear();
    status_.fill(0);
    at_ = {};
    points_at_.fill(kNever);
    slide_ = slide_was_ = {};
    dead_ = launch_ = extra_ = started_ = turned_[0] = turned_[1] = kNever;
    over_ = running_ = ringing_ = false;
    hits_ = fired_ = launches_ = beats_ = rocks_ = heading_ = 0;
    player_ = -1;
    lean_ = burn_ = halo_ = chase_ = dark_ = {};
    signs_ = {};
    watch_.reset();
    valid_ = false;
}

std::array<float, 2> AstdeluxBezel::placed(float x, float y) const {
    return {game_[0] + x * game_[2] / float(A::kScreenWidth), game_[1] + y * game_[3] / float(A::kScreenHeight)};
}

std::array<float, 2> AstdeluxBezel::painted(float x, float y) const {
    const auto on = placed(x, y);
    return {(on[0] - kPaintX) * kPaintColumns / kPaintWide, (on[1] - kPaintY) * kPaintRows / kPaintHigh};
}

void AstdeluxBezel::update(const AsteroidsDeluxe& a) {
    const uint64_t f = a.frame_count();
    if (valid_ && f != frame_ + 1) reset(); // a state, a rewind
    const double now = double(f);
    frame_ = f;
    std::erase_if(hits_seen_, [&](const Hit& h) { return now - h.at > 160.0; });
    std::erase_if(shots_, [&](double at) { return now - at > 60.0; });
    std::erase_if(beat_at_, [&](double at) { return now - at > 60.0; });
    glows_.clear();
    if (a.booting()) return;
    const bool game = a.game_running();
    const AsteroidsEvents e = watch_.update(a);
    // The objects of the player up: the page changes with the player.
    const int player = a.current_player();
    const bool same = valid_ && player == player_ && game == running_;
    if (game && !running_) started_ = now;
    player_ = player;
    running_ = game;
    valid_ = true;

    int rocks = 0, mines = 0;
    for (int i = 0; i < A::kObjects; ++i) {
        const uint8_t s = a.peek(uint16_t(A::kStatus + i)), was = status_[size_t(i)];
        const float x = a.object_x(i) - float(A::kLeftX);
        const float y = float(A::kTopY) - (float(a.peek(uint16_t(A::kYHigh + i)) * 256 + a.peek(uint16_t(A::kYLow + i))) / 8.0f + 128.0f);
        const bool here = s != 0 && !(s & 0x80);
        auto& at = at_[size_t(i)];
        if (here) {
            const bool mine = i < A::kShip && (s & 0x40);
            rocks += i < A::kShip && !mine;
            mines += mine;
            // What shines as it goes.
            const bool moved = was != 0 && !(was & 0x80) && std::hypot(x - at[0], y - at[1]) < 60.0f;
            const float x0 = moved ? at[0] : x, y0 = moved ? at[1] : y;
            if (i >= A::kShipShot) glows_.push_back({x0, y0, x, y, 0.55f, 46.0f, kCyan});
            else if (i >= A::kSaucerShot) glows_.push_back({x0, y0, x, y, 0.60f, 46.0f, kRed});
            else if (i == A::kSaucer) glows_.push_back({x0, y0, x, y, 0.55f, 85.0f, kGreen});
            else if (mine) glows_.push_back({x0, y0, x, y, 0.30f, 70.0f, kPink});
            else if (i == A::kShip) glows_.push_back({x0, y0, x, y, 0.30f + 0.80f * burn_.now, 80.0f, burn_.now > 0.3f ? kAmber : kCyan});
        } else if (same && (s & 0x80) && was != 0 && !(was & 0x80) && i <= A::kSaucer) {
            // It has just blown up.
            Hit h{x, y, 1.0f, kAmber, now};
            const int size = was & 7;
            const bool mine = i < A::kShip && (was & 0x40);
            if (i == A::kShip) h.size = 1.8f, h.light = {1.0f, 0.50f, 0.20f};
            else if (i == A::kSaucer) h.size = 1.2f, h.light = kGreen;
            else h.size = size >= 4 ? 1.0f : size >= 2 ? 0.75f : 0.55f;
            if (mine) h.light = kPink;
            hits_seen_.push_back(h);
            if (i != A::kShip) {
                ++hits_;
                const int box = i == A::kSaucer ? (size >= 2 ? 3 : 4) : mine ? (size >= 4 ? 5 : size >= 2 ? 6 : 7) : size >= 4 ? 0 : size >= 2 ? 1 : 2;
                points_at_[size_t(box)] = now;
            }
        }
        at = {x, y};
        status_[size_t(i)] = s;
    }
    // All the rocks gone: the rockets leave.
    if (same && game && rocks == 0 && rocks_ > 0 && now - launch_ > 200.0 && now - started_ > 60.0) {
        launch_ = now;
        ++launches_;
    }
    rocks_ = rocks;

    if (e.shot) shots_.push_back(now), ++fired_;
    if (e.death) dead_ = now, over_ = e.last_life;
    if (e.extra_life) extra_ = now;

    // The beat: the POKEY's fourth channel starts to sound.
    const bool sounds = game && (a.pokey().audc(3) & 0x0F) != 0;
    if (sounds && !ringing_ && (beat_at_.empty() || now - beat_at_.back() >= 8.0)) beat_at_.push_back(now), ++beats_;
    ringing_ = sounds;

    const uint8_t ship = status_[A::kShip];
    const bool flying = game && ship != 0 && !(ship & 0x80);
    const int heading = a.peek(A::kHeading), by = int(int8_t(uint8_t(heading - heading_)));
    heading_ = heading;
    const bool turning = flying && same && std::abs(by) <= 6;
    if (turning && by < 0) turned_[0] = now;
    if (turning && by > 0) turned_[1] = now;
    const bool right = now - turned_[0] < 3.0, left = now - turned_[1] < 3.0;
    const bool thrust = flying && (a.latch() & 0x08), shield = flying && a.shield_on();
    const uint8_t saucer = status_[A::kSaucer];
    const bool hunted = game && saucer != 0 && !(saucer & 0x80);
    lean_.follow(right ? 1.0f : left ? -1.0f : 0.0f, 0.07f);
    burn_.follow(thrust ? 1.0f : 0.0f, thrust ? 0.22f : 0.09f);
    halo_.follow(shield ? 1.0f : 0.0f, shield ? 0.25f : 0.10f);
    chase_.follow(hunted ? 1.0f : 0.0f, 0.03f);
    const double gone = now - dead_;
    dark_.follow(gone < (over_ ? 260.0 : 130.0) ? 1.0f : 0.0f, gone < 60.0 ? 0.12f : 0.03f);
    // The painting slides against the ship; what leaves by an edge comes back by the
    // other: both have the same slide.
    slide_was_ = slide_;
    const std::array<float, 2> to = flying ? std::array{-std::sin(float(kTurn) * (at_[A::kShip][0] - 522.0f) / 1024.0f), -std::sin(float(kTurn) * (at_[A::kShip][1] - 394.0f) / 768.0f)} : std::array{0.0f, 0.0f};
    for (size_t k = 0; k < 2; ++k) slide_[k] += (to[k] - slide_[k]) * 0.03f;

    const std::array<bool, kSigns> on{right, !shots_.empty() && now - shots_.back() < 7.0, shield, thrust, game && now - extra_ < 150.0, hunted, game && mines > 0, left};
    for (size_t i = 0; i < on.size(); ++i) signs_[i].follow(on[i] ? 1.0f : 0.0f, on[i] ? 0.45f : 0.12f);
}

float AstdeluxBezel::between(double t) const { return float(std::clamp(t - double(frame_) + 1.0, 0.0, 1.0)); }

float AstdeluxBezel::power(double t) const {
    const float age = since(t, dead_);
    if (!over_ || age < 0.0f || age > kOverFrames) return 1.0f;
    if (age < 130.0f) return 1.0f - 0.92f * std::clamp((age - 70.0f) / 60.0f, 0.0f, 1.0f);
    if (age < 300.0f) return 0.08f;
    const float u = (age - 300.0f) / 120.0f;
    return 0.08f + 0.92f * std::clamp(u + 0.22f * std::sin(u * 19.0f) * (1.0f - u), 0.0f, 1.0f);
}

// The alarm's light: a beat every 40 frames.
float AstdeluxBezel::alarm(double t) const {
    const float age = since(t, dead_);
    if (age <= 0.0f || age > kAlarmFrames) return 0.0f;
    const float beat = 0.5f - 0.5f * std::cos(float(kTurn) * age / 40.0f);
    return beat * std::min(1.0f, (kAlarmFrames - age) / 40.0f) * power(t);
}

std::vector<BezelLamp> AstdeluxBezel::lamps(double t) const {
    std::vector<BezelLamp> out;
    const float u = between(t);
    for (const Glow& g : glows_) {
        BezelLamp l{g.x0 + (g.x1 - g.x0) * u, g.y0 + (g.y1 - g.y0) * u, g.light, g.reach, true};
        for (float& v : l.light) v *= g.much;
        out.push_back(l);
    }
    for (const Hit& h : hits_seen_) {
        const float much = 2.1f * h.size * knock(since(t, h.at), 2.0f, h.size > 1.5f ? 26.0f : 13.0f);
        if (much < 0.02f) continue;
        BezelLamp l{h.x, h.y, h.light, 110.0f + 70.0f * h.size, false};
        for (float& v : l.light) v *= much;
        out.push_back(l);
    }
    return out;
}

AstdeluxBezel::Rgb AstdeluxBezel::flash(const std::vector<BezelLamp>& lamps, float x, float y) const {
    Rgb sum{};
    for (const BezelLamp& l : lamps) {
        const auto p = painted(l.x, l.y);
        const float dx = x - p[0], dy = y - p[1], r = l.reach * 1.2f, near = r * r / (r * r + dx * dx + dy * dy);
        add(sum, l.light, near * near);
    }
    if (const float most = std::max({sum[0], sum[1], sum[2]}); most > 2.0f)
        for (float& v : sum) v *= 2.0f / most;
    return sum;
}

std::array<float, 2> AstdeluxBezel::drift(float depth, double t) const {
    const float u = between(t), near = 3.0f + 21.0f * depth;
    return {near * (slide_was_[0] + (slide_[0] - slide_was_[0]) * u), 0.7f * near * (slide_was_[1] + (slide_[1] - slide_was_[1]) * u)};
}

AstdeluxBezel::Pose AstdeluxBezel::pose(size_t piece, double t) const {
    const Piece& p = pieces()[piece];
    Pose out;
    out.light = 1.0f - 0.45f * smooth(dark_.at(between(t)));
    if (p.kind == Edge) return out;
    const float u = between(t), mx = float(p.x) + float(p.w) / 2.0f, my = float(p.y) + float(p.h) / 2.0f;
    const auto by = [&](uint32_t n) { return chance(uint32_t(piece), n); };
    const auto slide = drift(p.depth, t);
    // It floats, each piece its own way: the near ones more.
    const float loose = p.kind == Rock ? 1.6f + 3.2f * p.depth : p.kind == Blast ? 0.0f : 3.0f;
    out.dx = slide[0] + loose * wave(t, 560.0 + 420.0 * double(by(1)), double(by(2)));
    out.dy = slide[1] + loose * wave(t, 480.0 + 390.0 * double(by(3)), double(by(4)));
    if (p.kind == Rock) out.turn = (0.022f + 0.030f * by(5)) * wave(t, 900.0 + 800.0 * double(by(6)), double(by(7)));
    // The shocks push it away, one after the other.
    if (p.kind != Blast)
        for (const Hit& h : hits_seen_) {
            const auto at = painted(h.x, h.y);
            const float dx = mx - at[0], dy = my - at[1], far = std::max(20.0f, std::hypot(dx, dy)), age = since(t, h.at) - far / 14.0f;
            const float push = (h.size > 1.5f ? 26.0f : 9.0f) * h.size * std::exp(-far / (h.size > 1.5f ? 420.0f : 190.0f)) * knock(age, 5.0f, 22.0f);
            if (push < 0.02f) continue;
            out.dx += push * dx / far;
            out.dy += push * dy / far;
            if (p.kind == Rock) out.turn += 0.006f * push * (by(8) < 0.5f ? -1.0f : 1.0f);
        }
    if (p.kind == Blast) {
        // It smoulders, and flares at each hit and each of the fighter's shots.
        float flare = 0.0f;
        for (const Hit& h : hits_seen_) flare += h.size * knock(since(t, h.at), 4.0f, 14.0f);
        for (const double at : shots_) flare += 0.14f * knock(since(t, at) - kBoltFrames, 2.0f, 7.0f);
        flare = std::min(flare, 1.5f);
        out.size = 1.0f + 0.030f * wave(t, 130.0, 0.0) + 0.24f * flare;
        out.turn = 0.10f * wave(t, 1400.0, 0.0) + 0.05f * flare;
        out.light = (0.80f + 0.08f * wave(t, 87.0, 0.2) + 0.9f * flare) * (0.4f + 0.6f * power(t));
    } else if (p.kind == Raider) {
        const float go = 58.0f * p.depth / 0.6f * smooth(chase_.at(u));
        out.dx += 0.77f * go;
        out.dy += 0.63f * go;
        out.turn = 0.02f * wave(t, 420.0, double(by(9)));
        out.light *= 0.85f + 0.55f * chase_.at(u);
    } else if (p.kind == Ship) {
        const float on = burn_.at(u), lost = dark_.at(u);
        out.dx += 17.0f * on - 10.0f * lost;
        out.dy += -4.0f * on + 9.0f * lost;
        out.turn = 0.075f * lean_.at(u) + 0.012f * wave(t, 610.0, 0.3) + 0.05f * lost;
        out.size = 1.0f + 0.012f * wave(t, 730.0, 0.1);
        for (const double at : shots_) out.dx -= 2.6f * knock(since(t, at), 2.0f, 5.0f);
        out.light *= (0.95f + 0.25f * on + 0.10f * halo_.at(u)) * (0.35f + 0.65f * power(t));
    }
    return out;
}

float AstdeluxBezel::twinkle(size_t star, double t) const {
    const uint32_t n = uint32_t(star);
    const float v = 0.5f + 0.5f * wave(t, 90.0 + 260.0 * double(chance(n, 1)), double(chance(n, 2)));
    return (0.45f + 0.75f * v * v) * (1.0f - 0.4f * dark_.at(between(t)));
}

float AstdeluxBezel::burn(double t) const { return burn_.at(between(t)); }
float AstdeluxBezel::flicker(int engine, double t) const { return 1.0f + 0.13f * wave(t, 5.3, 0.4 * engine) + 0.09f * wave(t, 3.1, 0.7 * engine); }
float AstdeluxBezel::halo(double t) const { return halo_.at(between(t)) * (0.85f + 0.15f * wave(t, 34.0, 0.0)); }
float AstdeluxBezel::chase(double t) const { return chase_.at(between(t)); }

std::vector<AstdeluxBezel::Bolt> AstdeluxBezel::bolts(double t) const {
    std::vector<Bolt> out;
    int n = fired_ - int(shots_.size());
    for (const double at : shots_) {
        const float along = since(t, at) / kBoltFrames;
        if (along > 0.0f && along < 1.0f) out.push_back({n & 1, along});
        ++n;
    }
    return out;
}

std::vector<AstdeluxBezel::Ring> AstdeluxBezel::rings(double t) const {
    std::vector<Ring> out;
    for (const Hit& h : hits_seen_) {
        const float age = since(t, h.at), life = h.size > 1.5f ? 80.0f : 34.0f;
        if (age <= 0.0f || age >= life) continue;
        const float left = 1.0f - age / life;
        out.push_back({50.0f + age * (h.size > 1.5f ? 9.0f : 5.0f), 0.8f * std::min(1.0f, h.size) * left * left, h.light});
    }
    return out;
}

float AstdeluxBezel::dim(double t) const {
    const float red = alarm(t);
    return (0.58f - 0.16f * red) * (0.30f + 0.70f * power(t));
}

AstdeluxBezel::Rgb AstdeluxBezel::rail(int side, float y, double t) const {
    Rgb out{};
    const float x = side ? kWidth - 172.0f : 172.0f, on = power(t);
    for (const double at : shots_) {
        const float head = kRailFoot - kPulse * since(t, at), behind = y - head; // a tail under it
        if (behind > -120.0f && behind < 900.0f) add(out, kCyan, 0.85f * (behind < 0.0f ? bell(behind, 45.0f) : std::exp(-behind / 210.0f)));
    }
    for (const Hit& h : hits_seen_) {
        // The nearer that side, the sooner and the stronger.
        const auto spot = placed(h.x, h.y);
        const float hy = spot[1], far = std::abs(spot[0] - x), age = since(t, h.at) - far / 170.0f;
        if (age <= 0.0f || age > 70.0f) continue;
        const float run = age * 34.0f, near = bell(std::abs(y - hy) - run, 90.0f);
        add(out, h.light, std::min(1.2f, h.size * (0.45f + 0.75f * std::max(0.0f, 1.0f - far / 2600.0f))) * near * std::max(0.0f, 1.0f - age / 60.0f));
    }
    // The launch: its fire lights the rails around it.
    const Launch l = launch(side, t);
    if (l.fire > 0.01f) add(out, kAmber, 1.1f * l.fire * bell(y - (kPadFoot - l.up), 330.0f));
    // A bonus ship: gold runs up.
    if (const float age = since(t, extra_); age > 0.0f && age < 150.0f)
        add(out, {1.0f, 0.80f, 0.25f}, 0.9f * std::pow(0.5f + 0.5f * float(std::cos(kTurn * double((y + age * 26.0f) / 700.0f))), 6.0f) * std::min(1.0f, (150.0f - age) / 40.0f));
    // Between two games, a slow wave.
    if (!running_) add(out, kCyan, 0.28f * std::pow(0.5f + 0.5f * wave(t, 420.0, double(y) / 2600.0), 8.0f));
    for (float& v : out) v *= on;
    add(out, kRed, 0.95f * alarm(t));
    return out;
}

AstdeluxBezel::Rgb AstdeluxBezel::bar(int side, int which, float x, double t) const {
    Rgb out{};
    // Each beat takes the next bar, from the game to the edge.
    int n = beats_ - int(beat_at_.size());
    for (const double at : beat_at_) {
        const int mine = n++ & 3;
        if (mine != which) continue;
        const float age = since(t, at), head = kBarEnd - 24.0f * age, behind = x - head;
        if (age > 0.0f) add(out, kOrange, 1.1f * (behind < 0.0f ? bell(behind, 40.0f) : std::exp(-behind / 260.0f)) * std::exp(-age / 14.0f));
    }
    add(out, rail(side, kBars[which][0], t), 0.8f);
    return out;
}

AstdeluxBezel::Rgb AstdeluxBezel::lit(int sign, double t) const {
    float v = signs_[size_t(sign)].at(between(t));
    if (sign == Saucer || sign == Mine) v *= 0.72f + 0.28f * wave(t, 44.0, sign * 0.5); // a danger beats
    // Between two games they light one after the other, down one side and up the other.
    if (!running_) {
        const float place = float(sign < 4 ? sign : 11 - sign), at = float(std::fmod(t / 26.0, 14.0));
        v = 0.75f * bell(at - place, 0.8f);
    }
    if (const float age = since(t, launch_); age > 0.0f && age < 110.0f) { // the rocket goes by
        const auto& s = AstdeluxBezel::sign(sign);
        v = std::max(v, bell(kPadFoot - launch(sign < 4 ? 0 : 1, t).up - 100.0f - float(s.y), 240.0f));
    }
    Rgb out{};
    add(out, sign == Saucer ? kGreen : sign == Mine ? kPink : sign == Shield ? kCyan : kOrange, v * power(t));
    add(out, kRed, alarm(t));
    return out;
}

float AstdeluxBezel::points(int box, double t) const {
    const float age = since(t, points_at_[size_t(box)]);
    return age <= 0.0f ? 0.0f : std::min(1.0f, age / 3.0f) * std::exp(-age / 45.0f) * power(t);
}

AstdeluxBezel::Launch AstdeluxBezel::launch(int side, double t) const {
    Launch out;
    const float age = since(t, launch_) - 7.0f * float(side);
    if (age <= 0.0f || age > kIgnition + kClimb + kReload + 20.0f) return out;
    if (age < kIgnition) {
        out.fire = 0.8f * age / kIgnition * (1.0f + 0.12f * wave(t, 5.0, 0.0));
        out.up = 3.0f * std::max(0.0f, wave(t, 4.0, 0.0)) * age / kIgnition;
    } else if (age < kIgnition + kClimb) {
        const float u = (age - kIgnition) / kClimb;
        out.up = 3400.0f * u * u;
        out.fire = 1.0f + 0.12f * wave(t, 5.0, 0.0);
    } else {
        out.gone = true;
        out.next = 400.0f * (1.0f - smooth((age - kIgnition - kClimb - 10.0f) / kReload));
    }
    return out;
}

} // namespace ae
