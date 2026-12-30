#include "core/pacman_bezel.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace ae {

namespace {

using B = PacManBezel;
using namespace pacman_pieces;
constexpr double kTurn = 2.0 * std::numbers::pi, kNever = -1.0e6;
constexpr float kDance = 250.0f, kSlump = 100.0f, kGone = 110.0f, kReturn = 45.0f;
constexpr uint16_t kDotsEaten = 0x4E0E, kFruitPlace = 0x4DD2; // 0: no fruit on the maze
constexpr int kDots = 244;

// Exact however long the game lasts.
float wave(double t, double frames, double ahead) { return float(std::sin((std::fmod(t / frames, 1.0) + ahead) * kTurn)); }
float since(double t, double at) { return float(t - at) + 1.0f; }
// A quick rise, then a slow fall.
float knock(float age, float rise, float fall) { return age <= 0.0f || age > fall * 8.0f ? 0.0f : std::min(1.0f, age / rise) * std::exp(-age / fall); }
float smooth(float u) {
    u = std::clamp(u, 0.0f, 1.0f);
    return u * u * (3.0f - 2.0f * u);
}
// Goes too far, then settles: 0 to 1.
float spring(float age, float frames) {
    if (age <= 0.0f) return 0.0f;
    const float u = age / frames;
    return 1.0f - std::exp(-4.0f * u) * std::cos(7.0f * u);
}

// The faces: where a Pac-Man stands, his mouth, his eyes, his two hands (the one
// he strikes with first), his boots.
struct Face {
    int id;
    float x, y;                       // under his feet
    float mouth[4], eyes[2][4];       // middle and reach
    float hands[2][3], boots[2][3];   // middle and reach
    double ahead;                     // of the beat
};
constexpr Face kFaces[] = {
    {HautGauche, 440, 322, {487, 168, 64, 42}, {{473, 113, 27, 36}, {508, 108, 22, 30}}, {{541, 48, 48}, {386, 152, 42}}, {{483, 250, 46}, {443, 285, 52}}, 0.0},
    {HautDroite, 1600, 284, {1601, 167, 64, 42}, {{1582, 101, 30, 34}, {0, 0, 0, 0}}, {{1492, 104, 58}, {1655, 200, 42}}, {{1563, 262, 50}, {1632, 262, 50}}, 0.5},
    {BasGauche, 520, 880, {520, 752, 92, 60}, {{502, 678, 44, 52}, {549, 661, 36, 46}}, {{618, 622, 62}, {332, 692, 66}}, {{596, 838, 80}, {410, 802, 62}}, 0.25},
    {BasDroite, 1600, 896, {1600, 738, 92, 60}, {{1564, 650, 34, 46}, {1614, 662, 38, 50}}, {{1525, 578, 72}, {1758, 632, 72}}, {{1530, 855, 66}, {1602, 862, 66}}, 0.75},
};
struct Fruit {
    int id;
    float x, y; // the top of their stems
};
constexpr Fruit kFruits[] = {{Cerises0, 566, 271}, {Cerises1, 338, 301}, {Cerises2, 1894, 300}, {Cerises3, 442, 526}, {Cerises4, 1666, 504}, {Cerises5, 248, 705}};
constexpr float kGhost[2] = {1545.0f, 315.0f}, kGhostEyes[2] = {1543.0f, 296.0f};

} // namespace

std::array<float, 2> PacManBezel::ring_edges(float turn) {
    const float at = (turn - std::floor(turn)) * float(kRing);
    const int i = int(at) % kRing, j = (i + 1) % kRing;
    const float u = at - std::floor(at);
    return {kRingInner[i] * (1.0f - u) + kRingInner[j] * u, kRingOuter[i] * (1.0f - u) + kRingOuter[j] * u};
}

std::array<float, 2> PacManBezel::Pose::at(float px, float py) const {
    float bx = px, by = py;
    for (const Pull& p : pulls) {
        const float ox = px - p.x, oy = py - p.y;
        if (std::abs(ox) >= p.rx || std::abs(oy) >= p.ry) continue;
        const float far = std::hypot(ox / p.rx, oy / p.ry);
        if (far >= 1.0f) continue;
        const float much = smooth((1.0f - far) / (1.0f - p.firm));
        bx += much * (p.dx + ox * p.wide - oy * p.turn);
        by += much * (p.dy + oy * p.high + ox * p.turn);
    }
    const float ox = (bx - x) * wide, oy = (by - y) * high, c = std::cos(turn), s = std::sin(turn);
    return {x + dx + ox * c - oy * s, y + dy + ox * s + oy * c};
}

void PacManBezel::reset() {
    watch_.reset();
    hits_.clear();
    dead_ = won_ = extra_ = fruit_ = back_ = kNever;
    last_ = scared_ = fruit_out_ = away_ = false;
    fear_ = white_ = slump_ = {};
    score_ = dots_eaten_ = player_ = 0;
    valid_ = played_ = false;
}

void PacManBezel::update(const PacMan& p) {
    const uint64_t f = p.frame_count();
    if (valid_ && f != frame_ + 1) reset(); // a state, a rewind
    const double now = double(f);
    frame_ = f;
    valid_ = true;

    const bool game = p.game_running();
    const PacManEvents e = watch_.update(p);
    const int player = p.current_player(), score = p.score(player), dots = p.peek(kDotsEaten);
    const bool same = game && played_ && player == player_;
    const bool scared = game && p.peek(PacMan::kEnergizer) != 0 && p.peek(PacMan::kDeath) == 0;
    const bool fruit = game && p.peek(kFruitPlace) != 0;
    if (same) {
        if (dots == kDots && dots_eaten_ == kDots - 1) {
            won_ = now;
            ++wins_;
        }
        // Gone with at least its hundred points: eaten.
        if (fruit_out_ && !fruit && score - score_ >= 100 && !e.ghost_eaten) {
            fruit_ = now;
            ++fruits_;
        }
    }
    if (e.ghost_eaten) {
        hits_.add(now);
        ++punches_;
        away_ = true;
    }
    if (e.death) {
        dead_ = now;
        last_ = e.last_life;
    }
    if (e.extra_life) extra_ = now;
    // The ghost comes back a while after, once nobody is blue.
    const double hit = *std::max_element(hits_.at.begin(), hits_.at.end());
    if (away_ && now - hit > double(kGone) && !scared) {
        away_ = false;
        back_ = now;
    }

    // The colour the game gives to its blue ghosts: they blink white near the end.
    bool white = false;
    if (scared) {
        const auto s = p.sprites();
        for (int i = 1; i <= 5; ++i) white = white || s.colour(i) == 0x12;
    }
    fear_.follow(scared ? 1.0f : 0.0f, 0.12f);
    white_.follow(white ? 1.0f : 0.0f, 0.35f);
    const bool low = now - dead_ < double(last_ ? 3.0f * kSlump : kSlump) && dead_ > kNever;
    slump_.follow(low ? 1.0f : 0.0f, low ? 0.10f : 0.07f);
    scared_ = scared;
    fruit_out_ = fruit;
    score_ = score;
    dots_eaten_ = dots;
    player_ = player;
    played_ = game;
}

float PacManBezel::between(double t) const { return float(std::clamp(t - double(frame_) + 1.0, 0.0, 1.0)); }
float PacManBezel::slump(double t) const { return slump_.at(between(t)); }

float PacManBezel::dance(double t) const {
    const float age = since(t, won_), extra = since(t, extra_);
    return std::max(smooth(age / 12.0f) * smooth((kDance - age) / 30.0f), smooth(extra / 8.0f) * smooth((100.0f - extra) / 25.0f));
}

float PacManBezel::light(double t) const { return 1.0f - 0.42f * slump(t); }

// 1: only its eyes; then it comes back, down to 0.
float PacManBezel::ghost_gone(double t) const {
    if (away_) return 1.0f;
    return 1.0f - spring(since(t, back_), kReturn);
}

PacManBezel::Eyes PacManBezel::eyes(double t) const {
    if (!away_) return {0.0f, 0.0f, 0.0f};
    const float age = since(t, *std::max_element(hits_.at.begin(), hits_.at.end()));
    // A start, then away to the maze, faster and faster.
    const float go = std::max(0.0f, age - 14.0f) / 60.0f, far = go * go;
    const float x = kGhostEyes[0] - 260.0f * far, y = kGhostEyes[1] - 10.0f * std::sin(std::min(age / 14.0f, 1.0f) * 3.14159f) + 90.0f * far + 7.0f * std::sin(age * 0.22f) * std::min(1.0f, go * 3.0f);
    return {x, y, age <= 0.0f ? 0.0f : smooth((1.0f - go) / 0.25f)};
}

PacManBezel::Pose PacManBezel::pose(int piece, double t) const {
    Pose out; // as in the drawing
    const float u = between(t), fall = slump(t);

    for (const Face& f : kFaces) {
        if (piece != f.id) continue;
        const float joy = dance(t);
        if (joy <= 0.001f && fall <= 0.001f) return out;
        // They dance on one beat, each at his own moment.
        const float s = wave(t, 40.0, f.ahead), up = std::abs(wave(t, 80.0, f.ahead)), land = 1.0f - up;
        out.x = f.x;
        out.y = f.y;
        out.dy = -16.0f * joy * up + 3.0f * fall;
        const float squash = 0.068f * joy * (land * land * 2.0f - 1.0f) + 0.085f * fall;
        out.high = 1.0f - squash;
        out.wide = 1.0f + 0.7f * squash;
        out.turn = 0.057f * joy * s + (f.x < kRingX ? -0.05f : 0.05f) * fall;
        out.shut = joy > 0.75f;
        auto& p = out.pulls;
        // The mouth: shuts when he slumps, wide open when he is glad.
        p.push_back({f.mouth[0], f.mouth[1], f.mouth[2], f.mouth[3], 0.45f, 0.0f, 0.0f, 0.0f, 0.10f * joy - 0.62f * fall});
        // A sad one: its corners go down, its middle up.
        if (fall > 0.01f) {
            const float r = 0.62f * f.mouth[2];
            for (const float side : {-0.80f, 0.80f}) p.push_back({f.mouth[0] + side * f.mouth[2], f.mouth[1] - 0.10f * f.mouth[3], r, 1.15f * r, 0.15f, 0.0f, 0.52f * r * fall});
            p.push_back({f.mouth[0], f.mouth[1], 0.75f * f.mouth[2], f.mouth[3], 0.15f, 0.0f, -0.24f * f.mouth[3] * fall});
        }
        for (const auto& e : f.eyes)
            if (e[2] > 0.0f && !out.shut) p.push_back({e[0], e[1], e[2], e[3], 0.62f, 0.0f, 0.10f * fall * e[3], 0.0f, -0.30f * fall});
        for (int k = 0; k < 2; ++k) {
            const float side = f.hands[k][0] < f.x ? -1.0f : 1.0f, way = k ? -1.0f : 1.0f, r = f.hands[k][2];
            const float cheer = joy * (0.6f + 0.4f * way * s);
            p.push_back({f.hands[k][0], f.hands[k][1], r, r, 0.55f, side * 0.03f * r * s * joy, r * (0.05f * way * s * joy - 0.20f * cheer + 0.20f * fall), 0.10f * cheer, 0.10f * cheer,
                         side * way * 0.07f * s * joy + side * 0.22f * fall});
            const float b = f.boots[k][2];
            p.push_back({f.boots[k][0], f.boots[k][1], b, b, 0.50f, 0.03f * b * way * s * joy, -0.14f * b * std::max(0.0f, way * s) * joy, 0.0f, 0.0f, way * 0.11f * s * joy});
        }
        return out;
    }

    if (piece == Boxeur) {
        // The glove goes, and the arm with it, then comes back.
        float punch = 0.0f;
        for (const double at : hits_.at) {
            const float age = since(t, at);
            if (age > 0.0f && age < 90.0f) punch = std::max(punch, age < 6.0f ? smooth(age / 6.0f) : std::exp(-(age - 6.0f) / 13.0f));
        }
        if (punch <= 0.002f && fall <= 0.001f) return out;
        out.x = 480.0f;
        out.y = 500.0f;
        out.dx = 6.0f * punch - 7.0f * fall;
        out.dy = 8.0f * fall;
        out.turn = 0.05f * punch - 0.07f * fall;
        out.shut = fall > 0.5f;
        out.pulls.push_back({653.0f, 437.0f, 78.0f, 64.0f, 0.58f, 92.0f * punch - 10.0f * fall, 30.0f * fall, 0.18f * punch, 0.18f * punch, 0.25f * fall});
        return out;
    }
    if (piece == Coureur) {
        if (fall <= 0.001f) return out;
        out.x = 1560.0f;
        out.y = 450.0f;
        out.dy = 5.0f * fall;
        out.turn = 0.05f * fall;
        out.shut = fall > 0.5f;
        out.pulls.push_back({1592.0f, 448.0f, 66.0f, 62.0f, 0.30f, 0.0f, 0.0f, 0.0f, -0.22f * fall});
        return out;
    }
    if (piece == Fantome) {
        const float gone = ghost_gone(t), fear = fear_.at(u);
        out.x = kGhost[0];
        out.y = kGhost[1];
        // It trembles as long as the game's are blue.
        out.dx = 2.6f * fear * wave(t, 6.0, 0.0) + 135.0f * std::max(0.0f, gone) - 5.0f * std::max(0.0f, -gone);
        out.alpha = away_ ? 0.0f : 1.0f;
        out.white = white_.at(u);
        if (fear > 0.001f) {
            out.pulls.push_back({1492.0f, 274.0f, 30.0f, 32.0f, 0.45f, 0.0f, 0.0f, 0.0f, 0.0f, 0.25f * fear * wave(t, 16.0, 0.0)});
            // Its foot ripples.
            for (int k = 0; k < 3; ++k) out.pulls.push_back({1497.0f + 13.0f * float(k), 338.0f + 10.0f * float(k), 24.0f, 20.0f, 0.2f, 3.5f * fear * wave(t, 30.0, 0.25 * k), 2.0f * fear * wave(t, 34.0, 0.3 * k)});
        }
        return out;
    }
    if (piece == TraitsFantome) {
        out.alpha = 1.0f - std::clamp(ghost_gone(t), 0.0f, 1.0f);
        return out;
    }
    for (const Fruit& f : kFruits)
        if (piece == f.id) {
            const float age = since(t, fruit_), eaten = knock(age, 4.0f, 30.0f);
            if (eaten <= 0.002f) return out;
            out.x = f.x;
            out.y = f.y;
            out.turn = 0.35f * eaten * wave(age, 26.0, 0.0);
            out.dy = -22.0f * eaten;
            out.wide = out.high = 1.0f + 0.22f * eaten;
            return out;
        }
    return out; // the bubbles, the stars, the speed lines
}

PacManBezel::Tint PacManBezel::ring(float turn, double t) const {
    turn -= std::floor(turn);
    Tint out{{1.0f, 1.0f, 1.0f}, 0.0f};
    const auto lay = [&](const Rgb& c, float much) {
        much = std::clamp(much, 0.0f, 1.0f);
        if (much <= 0.0f) return;
        const float all = out.much + much * (1.0f - out.much);
        for (size_t k = 0; k < 3; ++k) out.colour[k] = (out.colour[k] * out.much * (1.0f - much) + c[k] * much) / all;
        out.much = all;
    };
    constexpr Rgb kBlue{0.0f, 0.42f, 1.0f}, kRed{0.85f, 0.0f, 0.0f};
    // Blue as long as the ghosts are, without a beat.
    lay(kBlue, fear_.at(between(t)));
    // The maze is done: blue and white run round, as it blinks.
    if (const float age = since(t, won_); age > 0.0f && age < kDance)
        lay(kBlue, dance(t) * smooth(0.5f + 1.6f * float(std::sin((double(turn) * 12.0 - std::fmod(t / 40.0, 1.0)) * kTurn))));
    lay(kRed, slump(t));
    return out;
}

} // namespace ae
