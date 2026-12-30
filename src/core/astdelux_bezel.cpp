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
constexpr float kAlarmFrames = 150.0f, kOverFrames = 420.0f, kPulse = 62.0f; // a pulse: pixels a frame
constexpr float kIgnition = 26.0f, kClimb = 74.0f, kReload = 90.0f; // of a launch
constexpr B::Rgb kCyan{0.45f, 0.90f, 1.0f}, kAmber{1.0f, 0.62f, 0.22f}, kGreen{0.42f, 1.0f, 0.48f}, kPink{1.0f, 0.35f, 0.94f}, kRed{1.0f, 0.12f, 0.06f}, kOrange{1.0f, 0.31f, 0.0f};

// Exact however long the game lasts.
float wave(double t, double frames, double ahead) { return float(std::sin((std::fmod(t / frames, 1.0) + ahead) * kTurn)); }
float since(double t, double at) { return float(t - at) + 1.0f; }
float smooth(float u) {
    u = std::clamp(u, 0.0f, 1.0f);
    return u * u * (3.0f - 2.0f * u);
}
float bell(float far, float half) { return std::exp(-(far * far) / (half * half)); }

void add(B::Rgb& to, const B::Rgb& c, float much) {
    for (size_t k = 0; k < 3; ++k) to[k] += c[k] * much;
}

} // namespace

const AstdeluxBezel::Sign& AstdeluxBezel::sign(int i) { return astdelux_pieces::kSigns[i]; }

void AstdeluxBezel::reset() {
    hits_seen_.clear();
    shots_.clear();
    beat_at_.clear();
    status_.fill(0);
    points_at_.fill(kNever);
    dead_ = launch_ = extra_ = started_ = turned_[0] = turned_[1] = kNever;
    over_ = running_ = ringing_ = false;
    hits_ = launches_ = beats_ = rocks_ = heading_ = 0;
    player_ = -1;
    signs_ = {};
    watch_.reset();
    valid_ = false;
}

std::array<float, 2> AstdeluxBezel::placed(float x, float y) const {
    return {game_[0] + x * game_[2] / float(A::kScreenWidth), game_[1] + y * game_[3] / float(A::kScreenHeight)};
}

void AstdeluxBezel::update(const AsteroidsDeluxe& a) {
    const uint64_t f = a.frame_count();
    if (valid_ && f != frame_ + 1) reset(); // a state, a rewind
    const double now = double(f);
    frame_ = f;
    std::erase_if(hits_seen_, [&](const Hit& h) { return now - h.at > 160.0; });
    std::erase_if(shots_, [&](double at) { return now - at > 60.0; });
    std::erase_if(beat_at_, [&](double at) { return now - at > 60.0; });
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
        if (here) {
            const bool mine = i < A::kShip && (s & 0x40);
            rocks += i < A::kShip && !mine;
            mines += mine;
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
        status_[size_t(i)] = s;
    }
    // All the rocks gone: the rockets leave.
    if (same && game && rocks == 0 && rocks_ > 0 && now - launch_ > 200.0 && now - started_ > 60.0) {
        launch_ = now;
        ++launches_;
    }
    rocks_ = rocks;

    if (e.shot) shots_.push_back(now);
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
