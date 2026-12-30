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
template <class L> float knocks(const L& all, double t, float rise, float fall) {
    float most = 0.0f;
    for (const double at : all.at) most = std::max(most, knock(since(t, at), rise, fall));
    return most;
}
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
    dots_.clear();
    hits_.clear();
    power_ = dead_ = won_ = extra_ = fruit_ = back_ = kNever;
    last_ = scared_ = fruit_out_ = away_ = false;
    fear_ = white_ = chew_ = swing_ = slump_ = {};
    look_x_ = look_y_ = {0.5f, 0.5f};
    step_ = step_was_ = 0.0;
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
        if (dots == dots_eaten_ + 1) {
            dots_.add(now);
            ++chews_;
            if (dots == kDots) {
                won_ = now;
                ++wins_;
            }
        }
        if (scared && !scared_) power_ = now;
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
    chew_.follow(game && now - *std::max_element(dots_.at.begin(), dots_.at.end()) < 14.0 ? 1.0f : 0.0f, 0.25f);
    swing_.follow(fruit ? 1.0f : 0.0f, 0.04f);
    const bool low = now - dead_ < double(last_ ? 3.0f * kSlump : kSlump) && dead_ > kNever;
    slump_.follow(low ? 1.0f : 0.0f, low ? 0.10f : 0.07f);
    if (game) {
        const auto s = p.sprites();
        const int pac = s.swapped ? 1 : 5;
        look_x_.follow(std::clamp(p.sprite_centre_x(pac) / float(PacMan::kScreenWidth), 0.0f, 1.0f), 0.10f);
        look_y_.follow(std::clamp(float(s.native_x(pac) + 8) / float(PacMan::kScreenHeight), 0.0f, 1.0f), 0.10f);
    } else {
        look_x_.follow(0.5f, 0.05f);
        look_y_.follow(0.5f, 0.05f);
    }
    // The beat: quicker in a game, more so with an energizer or at the end of a maze.
    step_was_ = step_;
    const double pace = now - won_ < double(kDance) ? 1.0 / 30.0 : game ? 1.0 / 54.0 + (1.0 / 30.0 - 1.0 / 54.0) * double(fear_.now) : 1.0 / 76.0;
    step_ += pace * (1.0 - 0.9 * double(slump_.now));

    scared_ = scared;
    fruit_out_ = fruit;
    score_ = score;
    dots_eaten_ = dots;
    player_ = player;
    played_ = game;
}

float PacManBezel::between(double t) const { return float(std::clamp(t - double(frame_) + 1.0, 0.0, 1.0)); }
float PacManBezel::slump(double t) const { return slump_.at(between(t)); }
double PacManBezel::steps(double t) const { return step_was_ + (step_ - step_was_) * double(between(t)); }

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
    Pose out;
    const float u = between(t), fall = slump(t), joy = dance(t), fear = fear_.at(u);
    const double beat = steps(t);
    const float hit = knocks(hits_, t, 3.0f, 14.0f), power = knock(since(t, power_), 4.0f, 14.0f), awake = 1.0f - fall;
    const float lx = 2.0f * look_x_.at(u) - 1.0f, ly = 2.0f * look_y_.at(u) - 1.0f;
    // A mouth chews: shut and open again, eight times a second as his own does.
    const float bite = chew_.at(u) * (0.5f - 0.5f * wave(t, 15.0, 0.25));
    const auto blinks = [&](int who) {
        const double every = 190.0 + 37.0 * who, at = std::fmod(t + 61.0 * who, every);
        // Now and then twice.
        return at < 7.0 || (at > 15.0 && at < 21.0 && std::fmod(std::floor((t + 61.0 * who) / every), 3.0) == 1.0);
    };

    for (const Face& f : kFaces) {
        if (piece != f.id) continue;
        const float s = wave(beat, 1.0, f.ahead), up = std::abs(wave(beat, 2.0, f.ahead)), land = 1.0f - up;
        out.x = f.x;
        out.y = f.y;
        const float hop = (3.0f + 5.0f * fear + 20.0f * joy) * up * awake + 14.0f * power + 10.0f * hit;
        out.dy = -hop + 3.0f * fall;
        const float squash = (0.018f + 0.02f * fear + 0.05f * joy) * (land * land * 2.0f - 1.0f) * awake + 0.085f * fall - 0.05f * (power + hit);
        out.high = 1.0f - squash;
        out.wide = 1.0f + 0.7f * squash;
        out.turn = (0.012f + 0.045f * joy) * s * awake + (f.x < kRingX ? -0.05f : 0.05f) * fall;
        out.shut = (blinks(f.id) && fall < 0.1f) || joy > 0.75f;
        auto& p = out.pulls;
        // The mouth: chews, shuts when he slumps, wide open when he is glad.
        const float shut = std::max(0.42f * bite, 0.62f * fall) - 0.10f * std::max(joy, hit);
        p.push_back({f.mouth[0], f.mouth[1], f.mouth[2], f.mouth[3], 0.45f, 0.0f, -2.0f * bite, -0.05f * shut, -shut});
        // A sad one: its corners go down, its middle up.
        if (fall > 0.01f) {
            const float r = 0.62f * f.mouth[2];
            for (const float side : {-0.80f, 0.80f}) p.push_back({f.mouth[0] + side * f.mouth[2], f.mouth[1] - 0.10f * f.mouth[3], r, 1.15f * r, 0.15f, 0.0f, 0.52f * r * fall});
            p.push_back({f.mouth[0], f.mouth[1], 0.75f * f.mouth[2], f.mouth[3], 0.15f, 0.0f, -0.24f * f.mouth[3] * fall});
        }
        for (const auto& e : f.eyes)
            if (e[2] > 0.0f && !out.shut) p.push_back({e[0], e[1], e[2], e[3], 0.62f, 0.10f * e[2] * lx * awake, (0.07f * ly * awake + 0.10f * fall) * e[3], 0.0f, -0.30f * fall});
        for (int k = 0; k < 2; ++k) {
            const float side = f.hands[k][0] < f.x ? -1.0f : 1.0f, way = k ? -1.0f : 1.0f, r = f.hands[k][2];
            const float cheer = (k ? 0.5f : 1.0f) * std::max(hit, power) + joy * (0.6f + 0.4f * way * s);
            p.push_back({f.hands[k][0], f.hands[k][1], r, r, 0.55f, side * 0.03f * r * s, r * (0.05f * way * s * awake - 0.20f * cheer + 0.20f * fall), 0.10f * cheer, 0.10f * cheer,
                         side * way * (0.07f + 0.05f * fear) * s * awake + side * 0.22f * fall});
            const float b = f.boots[k][2];
            p.push_back({f.boots[k][0], f.boots[k][1], b, b, 0.50f, 0.03f * b * way * s * awake, -0.07f * b * std::max(0.0f, way * s) * awake * (1.0f + fear + joy), 0.0f, 0.0f, way * (0.05f + 0.06f * joy) * s * awake});
        }
        return out;
    }

    if (piece == Boxeur) {
        const float s = wave(beat, 1.0, 0.1), quick = std::max(0.0f, wave(t, 95.0, 0.0) - 0.75f) * 4.0f;
        out.x = 480.0f;
        out.y = 500.0f;
        // Drawn back, then the glove goes, and the arm with it.
        float punch = 0.0f;
        for (const double at : hits_.at) {
            const float age = since(t, at);
            if (age > 0.0f && age < 70.0f) punch = std::max(punch, age < 6.0f ? smooth(age / 6.0f) : std::exp(-(age - 6.0f) / 13.0f) * (1.0f + 0.15f * std::sin(age * 0.6f)));
        }
        const float jab = (4.0f + 12.0f * fear) * quick * awake;
        out.dx = -4.0f + 4.0f * s * awake + 6.0f * punch - 7.0f * fall;
        out.dy = 4.0f * wave(beat, 0.5, 0.0) * awake + 8.0f * fall;
        out.turn = 0.02f * s * awake + 0.05f * punch - 0.07f * fall;
        out.shut = blinks(5) || fall > 0.5f;
        out.pulls.push_back({653.0f, 437.0f, 78.0f, 64.0f, 0.58f, 92.0f * punch + jab - 10.0f * fall, 2.0f * s + 30.0f * fall, 0.18f * punch, 0.18f * punch, 0.25f * fall});
        if (!out.shut) out.pulls.push_back({541.0f, 413.0f, 24.0f, 38.0f, 0.60f, 2.0f * lx, 3.0f * ly});
        out.pulls.push_back({532.0f, 548.0f, 46.0f, 46.0f, 0.45f, 0.0f, 0.0f, 0.0f, 0.0f, 0.12f * s * awake});
        return out;
    }
    if (piece == Coureur) {
        const float s = wave(beat, 0.5, 0.0);
        out.x = 1560.0f;
        out.y = 450.0f;
        out.dx = 5.0f + 5.0f * wave(beat, 1.0, 0.0) * awake + 6.0f * fear + 8.0f * hit;
        out.dy = 3.0f * s * awake + 5.0f * fall;
        out.turn = 0.02f * wave(beat, 1.0, 0.3) * awake + 0.05f * fall;
        out.shut = blinks(6) || fall > 0.5f;
        // His mouth snaps at the ghost.
        const float snap = std::max(bite, fear * (0.5f + 0.5f * wave(beat, 0.5, 0.2))) * awake + 0.8f * fall;
        out.pulls.push_back({1592.0f, 448.0f, 66.0f, 62.0f, 0.30f, 0.0f, 0.0f, 0.0f, -0.28f * snap});
        out.pulls.push_back({1476.0f, 462.0f, 40.0f, 46.0f, 0.45f, -3.0f * s * awake, 4.0f * s * awake, 0.0f, 0.0f, 0.20f * s * awake});
        return out;
    }
    if (piece == Fantome) {
        const float gone = ghost_gone(t);
        out.x = kGhost[0];
        out.y = kGhost[1];
        // It shakes; when a life is lost it is the one that laughs.
        const float laugh = fall * std::abs(wave(t, 24.0, 0.0));
        out.dx = (1.0f + 1.6f * fear) * wave(t, 6.0, 0.0) * awake + 4.0f * fear * wave(beat, 1.0, 0.0) + 135.0f * std::max(0.0f, gone) - 5.0f * std::max(0.0f, -gone);
        out.dy = 3.0f * wave(t, 88.0, 0.0) - 7.0f * laugh;
        out.turn = 0.025f * wave(t, 88.0, 0.3) + 0.06f * wave(t, 24.0, 0.2) * fall;
        out.alpha = away_ ? 0.0f : 1.0f;
        out.white = white_.at(u);
        auto& p = out.pulls;
        p.push_back({1492.0f, 274.0f, 30.0f, 32.0f, 0.45f, 0.0f, 0.0f, 0.0f, 0.0f, 0.25f * wave(t, 26.0 - 10.0 * double(fear), 0.0)});
        // Its foot ripples.
        for (int k = 0; k < 3; ++k) p.push_back({1497.0f + 13.0f * float(k), 338.0f + 10.0f * float(k), 24.0f, 20.0f, 0.2f, 3.5f * wave(t, 30.0, 0.25 * k), 2.0f * wave(t, 34.0, 0.3 * k)});
        return out;
    }

    for (const Fruit& f : kFruits)
        if (piece == f.id) {
            const float much = 0.045f + 0.20f * swing_.at(u) + 0.12f * joy, eaten = knock(since(t, fruit_), 4.0f, 30.0f);
            out.x = f.x;
            out.y = f.y;
            // Their own weight: the same pace for all, not together.
            out.turn = much * wave(t, 104.0, 0.17 * f.id) * awake + 0.35f * eaten * wave(t, 26.0, 0.0);
            out.dy = -22.0f * eaten - 8.0f * joy * std::abs(wave(beat, 2.0, 0.2 * f.id));
            out.wide = out.high = 1.0f + 0.22f * eaten;
            return out;
        }
    if (piece >= Bulle0 && piece <= Bulle9) {
        const int i = piece - Bulle0;
        const Piece& q = kPieces[piece];
        out.x = q.x + q.w / 2.0f;
        out.y = q.y + q.h / 2.0f;
        const double slow = 230.0 + 23.0 * i;
        out.dx = 3.0f * wave(t, slow * 1.37, 0.31 * i);
        out.dy = 6.0f * wave(t, slow, 0.17 * i);
        // An energizer goes off: a push from the screen, the nearest first.
        const float far = std::hypot(out.x - kRingX, out.y - kRingY), age = since(t, power_) - far / 45.0f, push = knock(age, 5.0f, 16.0f) + joy * 0.5f * std::abs(wave(beat, 2.0, 0.13 * i));
        out.dx += 18.0f * push * (out.x - kRingX) / far;
        out.dy += 18.0f * push * (out.y - kRingY) / far;
        const float wobble = 0.03f * wave(t, 47.0 + i, 0.1 * i) + 0.12f * push * wave(t, 17.0, 0.0);
        out.wide = 1.0f + wobble;
        out.high = 1.0f - wobble;
        return out;
    }
    if (piece == EtoileHaut || piece == EtoileBas) {
        const Piece& q = kPieces[piece];
        out.x = q.x + q.w / 2.0f;
        out.y = q.y + q.h / 2.0f + 2.0f;
        // It turns on itself as a coin when something is won, sways else.
        float spin = 0.0f;
        for (const double at : hits_.at) spin = std::max(spin, smooth(since(t, at) / 40.0f) * (since(t, at) < 40.0f ? 1.0f : 0.0f));
        const float turning = float(kTurn) * spin;
        out.wide = std::cos(turning) * (1.0f + 0.04f * wave(t, 80.0, 0.0));
        out.high = 1.0f + 0.04f * wave(t, 80.0, 0.0);
        if (joy > 0.01f) out.wide *= 1.0f - joy + joy * wave(t, 48.0, 0.25);
        out.turn = 0.05f * wave(t, 130.0, piece == EtoileHaut ? 0.0 : 0.5) * awake + (piece == EtoileHaut ? 0.3f : -0.3f) * fall;
        return out;
    }

    // The speed lines slide the way they go, and shine with what moves.
    struct Line {
        int id;
        float dx, dy, speed;
    };
    const float strike = knocks(hits_, t, 3.0f, 22.0f), run = 0.55f + 0.45f * fear;
    const Line lines[] = {{TraitsBoxeur, 1.0f, 0.0f, std::max(0.45f, 1.2f * strike)}, {TraitsBasGauche, 0.72f, -0.69f, std::max({0.6f, strike, joy})}, {TraitsHautGauche, 0.87f, 0.5f, std::max({0.5f, strike, power})},
                          {TraitsHaut, -0.1f, 1.0f, std::max({0.5f, strike, power})}, {TraitsBasDroite, -0.36f, -0.93f, std::max({0.5f, strike, power})},
                          {TraitsFantome, -0.96f, 0.25f, away_ ? 0.0f : run}, {TraitsCoureur, -1.0f, 0.0f, run}};
    for (const Line& l : lines)
        if (piece == l.id) {
            const float s = wave(t, 21.0, 0.21 * l.id), along = 6.0f * l.speed * s;
            out.dx = along * l.dx;
            out.dy = along * l.dy;
            out.alpha = std::clamp(l.speed * (0.85f + 0.25f * wave(t, 33.0, 0.13 * l.id)), 0.0f, 1.0f) * awake;
            return out;
        }
    return out;
}

PacManBezel::Tint PacManBezel::ring(float turn, double t) const {
    turn -= std::floor(turn);
    // How far from its foot, both ways: 0 there, 1 at the top.
    const float up = 1.0f - 2.0f * std::abs(turn < 0.25f ? turn + 0.25f : turn - 0.75f);
    Tint out{{1.0f, 1.0f, 1.0f}, 0.0f};
    const auto lay = [&](const Rgb& c, float much) {
        much = std::clamp(much, 0.0f, 1.0f);
        if (much <= 0.0f) return;
        const float all = out.much + much * (1.0f - out.much);
        for (size_t k = 0; k < 3; ++k) out.colour[k] = (out.colour[k] * out.much * (1.0f - much) + c[k] * much) / all;
        out.much = all;
    };
    const auto band = [&](float at, float wide) { return std::exp(-(up - at) * (up - at) / (wide * wide)); };
    constexpr Rgb kBlue{0.0f, 0.42f, 1.0f}, kRed{0.85f, 0.0f, 0.0f}, kGold{1.0f, 0.66f, 0.0f};
    // The energizer: blue, that beats slowly; white again when the ghosts are.
    const float u = between(t), fear = fear_.at(u);
    lay(kBlue, fear * (0.78f + 0.22f * wave(t, 44.0, 0.0)) * (1.0f - white_.at(u)));
    // A bead for each dot, from the foot to the top.
    for (const double at : dots_.at)
        if (const float age = since(t, at); age > 0.0f && age < 110.0f) lay(kGold, 1.6f * band(age / 100.0f, 0.012f));
    for (const double at : hits_.at)
        if (const float age = since(t, at); age > 0.0f && age < 60.0f) lay(kGold, 1.3f * band(age / 45.0f, 0.10f));
    if (const float age = since(t, fruit_); age > 0.0f && age < 70.0f) lay(kRed, 1.3f * band(age / 50.0f, 0.12f));
    // The maze is done: blue and white run round, as it blinks.
    if (const float joy = dance(t); joy > 0.01f) lay(since(t, won_) < kDance ? kBlue : kGold, joy * smooth(0.5f + 1.6f * float(std::sin((double(turn) * 12.0 - std::fmod(t / 40.0, 1.0)) * kTurn))));
    lay(kRed, slump(t));
    return out;
}

} // namespace ae
