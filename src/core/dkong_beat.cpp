#include "core/dkong_beat.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>

namespace ae {

namespace {

constexpr uint16_t kCount = 0x6390, kBeating = 0x6391;
constexpr int kBox = 36;                // a limb's picture, its corner at kBoxX, kBoxY from the body sprite's
constexpr int kBoxX = 4, kBoxY = -20;
constexpr double kMiddle = 8.0;         // of him, from the body sprite's corner

// The right arm's joints, from the body sprite's corner, as drawn by the game
// with the fist up and on his chest.
struct Point {
    double x, y;
};
constexpr Point kElbowUp{29.5, -6.0}, kHandUp{23.5, -12.5};
constexpr Point kElbowLow{25.0, -2.5}, kHandLow{12.5, 0.5};
constexpr Point kBlow{11.5, 2.5}; // the fist as it lands
constexpr double kPi = 3.14159265358979;
constexpr double kWrist = 4.0; // from the elbow: past it, the fist, that never stretches

double smooth(double u) {
    u = std::clamp(u, 0.0, 1.0);
    return u * u * (3.0 - 2.0 * u);
}
double ramp(double c, double from, double to) { return std::clamp((c - from) / (to - from), 0.0, 1.0); }

// One fist: up from `rise`, down on his chest at `blow`.
void swing(DonkeyKongBeat::Arm& arm, double c, double rise, double blow, bool strikes) {
    constexpr double kRise = 14.0, kDown = 8.0;
    if (c < rise || c > blow + 12.0) return;
    if (c < blow) {
        const double down = strikes ? ramp(c, blow - kDown, blow) : smooth(ramp(c, blow - 12.0, blow));
        // Drawn back a little before the blow, which gathers speed.
        const double back = strikes ? 0.12 * std::sin(kPi * ramp(c, blow - kDown - 5.0, blow - kDown + 2.0)) : 0.0;
        arm.up = smooth(ramp(c, rise, rise + kRise)) * (1.0 - (strikes ? down * down : down)) + back;
        arm.fist = ramp(c, rise, rise + 5.0);
        if (!strikes) arm.fist = std::min(arm.fist, 1.0 - ramp(c, blow - 4.0, blow));
    } else if (strikes) { // it bounces, then rests there
        arm.up = 0.09 * std::sin(kPi * ramp(c, blow + 1.0, blow + 6.0));
        arm.fist = 1.0 - ramp(c, blow + 6.0, blow + 12.0);
    }
}

} // namespace

// The game's drawings: the right fist up from 33 to 64, the left one to 96, the
// right one to 128. The same here, with a blow on each thump.
DonkeyKongBeat::Stance DonkeyKongBeat::stance(double c) {
    Stance s;
    Arm &left = s.arms[0], &right = s.arms[1];
    if (c < 46.0) swing(left, c, 8.0, 32.0, true);
    else swing(left, c, 62.0, 96.0, true);
    if (c < 80.0) swing(right, c, 30.0, 64.0, true);
    else swing(right, c, 94.0, 125.0, false);
    // The foot across from the fist goes up with it, and stamps as it strikes.
    for (int i = 0; i < 2; ++i) s.feet[i] = std::clamp(s.arms[1 - i].up, 0.0, 1.0);
    if (c < 46.0) s.feet[1] = 0.0; // (the first blow: he gets ready, both feet down)
    for (const double blow : {32.0, 64.0, 96.0})
        if (c >= blow && c < blow + 10.0) s.nod = std::sin(kPi * std::sqrt((c - blow) / 10.0));
    s.teeth = ramp(c, 10.0, 14.0) * (1.0 - ramp(c, 118.0, 122.0));
    return s;
}

void DonkeyKongBeat::prepare(const DonkeyKong& dk) {
    if (ready_) return;
    ready_ = true;
    std::array<uint32_t, 256> px;
    auto empty = [](int w, int h) { return PosePicture{w, h, std::vector<uint32_t>(size_t(w) * size_t(h), kClear), {}}; };
    auto put_sprite = [&](PosePicture& p, int code, int colour, int x0, int y0) {
        const uint8_t s[4] = {100, uint8_t(code), uint8_t(colour), 100};
        dk.sprite_upright(s, px.data(), kClear);
        for (int y = 0; y < 16; ++y)
            for (int x = 0; x < 16; ++x)
                if (const uint32_t v = px[size_t(y * 16 + x)]; v != kClear) p.at(x0 + x, y0 + y) = v;
    };
    body_ = empty(kWide, kHigh);
    head_ = teeth_ = body_;
    put_sprite(body_, 0x25, 8, kBodyX, kBodyY);
    put_sprite(head_, 0x23, 7, kBodyX, kBodyY - 16);
    put_sprite(teeth_, 0x24, 7, kBodyX, kBodyY - 16);
    outline_ = teeth_.at(kBodyX + 8, kBodyY - 1); // his fur

    folded_ = empty(kBox, kBox);
    PosePicture raised = folded_, foot = folded_, lifted = folded_;
    put_sprite(folded_, 0xA9, 8, 11 - kBoxX, -12 - kBoxY);
    put_sprite(raised, 0x28, 8, 16 - kBoxX, -16 - kBoxY);
    put_sprite(foot, 0x27, 8, 12 - kBoxX, -kBoxY);
    put_sprite(lifted, 0xA6, 8, 14 - kBoxX, -kBoxY);
    // The ends of his ears are in the arms' sprites: with his head instead.
    for (int y = -12; y < -9; ++y)
        for (int x = 16; x < 18; ++x) {
            uint32_t& v = folded_.at(x - kBoxX, y - kBoxY);
            if (v == kClear) continue;
            for (PosePicture* p : {&head_, &teeth_}) p->at(kBodyX + x, kBodyY + y) = p->at(kBodyX + 15 - x, kBodyY + y) = v;
            v = kClear;
        }
    // The raised arm in two: the forearm with its fist, and the upper arm. A
    // bit of his ear, in the corner of the sprite, is neither.
    fist_ = empty(kBox, kBox);
    PosePicture upper = raised, rest = folded_;
    for (int y = 0; y < 16; ++y)
        for (int x = 0; x < 16; ++x) {
            uint32_t& v = upper.at(16 - kBoxX + x, -16 - kBoxY + y);
            const int ex = 2 * x - 26, ey = 2 * y - 20; // from the elbow, in halves
            const bool ear = x < 3 && y < 7, elbow = ex * ex + ey * ey <= 50;
            if (!ear && (y < 7 || elbow)) fist_.at(16 - kBoxX + x, -16 - kBoxY + y) = v;
            if (y < 7 && x != 2) v = kClear; // (2: of his shoulder)
        }
    // The arm on his chest without its hand, the fist's own being drawn there.
    for (int y = -2; y < 4; ++y)
        for (int x = 11; x < 16; ++x)
            if (uint32_t& v = rest.at(x - kBoxX, y - kBoxY); v != kClear) v = outline_;
    auto limb = [](PosePicture low, PosePicture high) {
        PoseWays ways = match_poses(low, high, kClear, 1, 6.0);
        return Limb{std::move(low), std::move(high), std::move(ways)};
    };
    arm_ = limb(std::move(rest), std::move(upper));
    leg_ = limb(std::move(foot), std::move(lifted));
}

void DonkeyKongBeat::update(const DonkeyKong& dk, bool front) {
    frame_ = double(dk.frame_count());
    // The count goes to 7F, then back to 0 as the beat ends.
    const double n = dk.peek(kBeating) ? dk.peek(kCount) : now_ == kEnd - 1.0 ? kEnd : 0.0;
    ended_ = now_ == kEnd;
    before_ = n == now_ + 1.0 ? now_ : n;
    now_ = front ? n : 0.0;
}

double DonkeyKongBeat::count(double t) const {
    return before_ + (now_ - before_) * std::clamp(t - (frame_ - 1.0), 0.0, 1.0);
}

void DonkeyKongBeat::put(const Limb& limb, double u, bool mirror, int k, std::vector<uint32_t>& out) const {
    std::vector<uint32_t> px;
    blend_poses(limb.low, limb.high, limb.ways, std::clamp(u, 0.0, 1.0), kClear, k, px, 0.0);
    const int w = kWide * k, size = kBox * k;
    for (int y = 0; y < size; ++y)
        for (int x = 0; x < size; ++x) {
            const uint32_t v = px[size_t(y) * size_t(size) + size_t(x)];
            if (v == kClear) continue;
            const int at = kBoxX * k + x;
            const int ox = kBodyX * k + (mirror ? 16 * k - 1 - at : at), oy = (kBodyY + kBoxY) * k + y;
            if (ox >= 0 && ox < w && oy >= 0 && oy < kHigh * k) out[size_t(oy) * size_t(w) + size_t(ox)] = v;
        }
}

// The forearm turned about its elbow, the fist at its end.
void DonkeyKongBeat::put_fist(const Arm& arm, bool mirror, int k, std::vector<uint32_t>& out) const {
    if (arm.fist <= 0.0) return;
    const double u = arm.up, grip = smooth(arm.fist);
    const Point hand{kHandLow.x + (kBlow.x - kHandLow.x) * grip, kHandLow.y + (kBlow.y - kHandLow.y) * grip};
    const Point elbow{kElbowLow.x + (kElbowUp.x - kElbowLow.x) * u, kElbowLow.y + (kElbowUp.y - kElbowLow.y) * u};
    auto angle = [](Point a, Point b) { return std::atan2(b.y - a.y, a.x - b.x); }; // up is negative, 0 to the left
    auto length = [](Point a, Point b) { return std::hypot(b.x - a.x, b.y - a.y); };
    const double drawn = angle(kElbowUp, kHandUp), low = angle(kElbowLow, hand);
    const double turn = low + (drawn - low) * u, reach = length(kElbowUp, kHandUp);
    const double far = length(kElbowLow, hand) + (reach - length(kElbowLow, hand)) * u -
                       2.5 * std::sin(kPi * std::clamp(u, 0.0, 1.0)); // (towards us half way, clear of his mouth)
    const double size = 0.6 + 0.4 * grip; // clenched: from the hand of the folded arm
    const int w = kWide * k, h = kHigh * k;
    auto source = [&](double x, double y) { // the dot seen there, from the elbow
        // Along the forearm and across it.
        const double a = -x * std::cos(turn) + y * std::sin(turn), b = x * std::sin(turn) + y * std::cos(turn);
        // The fist keeps its size, the forearm goes from the elbow to it.
        const double wrist = far - (reach - kWrist) * size;
        const double sa = a >= wrist ? kWrist + (a - wrist) / size : a > 0.0 ? a * kWrist / wrist : a;
        const double sb = a >= wrist ? b / size : b;
        const double sx = kElbowUp.x - sa * std::cos(drawn) + sb * std::sin(drawn);
        const double sy = kElbowUp.y + sa * std::sin(drawn) + sb * std::cos(drawn);
        const int px = int(std::floor(sx)) - kBoxX, py = int(std::floor(sy)) - kBoxY;
        return px < 0 || px >= kBox || py < 0 || py >= kBox ? kClear : fist_.at(px, py);
    };
    for (int py = 0; py < h; ++py)
        for (int qx = 0; qx < w; ++qx) {
            double x = (qx + 0.5) / k - kBodyX;
            if (mirror) x = 2.0 * kMiddle - x;
            x -= elbow.x;
            const double y = (py + 0.5) / k - kBodyY - elbow.y;
            if (x * x + y * y > 24.0 * 24.0) continue;
            uint32_t& to = out[size_t(py) * size_t(w) + size_t(qx)];
            uint32_t v = source(x, y);
            // On his chest, of the same colour, an edge of fur shows the fist.
            if (v == kClear && u < 0.8 && to != kClear)
                for (const auto& [dx, dy] : {Point{1, 0}, Point{-1, 0}, Point{0, 1}, Point{0, -1}})
                    if (source(x + dx, y + dy) != kClear) v = outline_;
            if (v != kClear) to = v;
        }
}

void DonkeyKongBeat::draw(double count, int k, std::vector<uint32_t>& out) const {
    const Stance s = stance(count);
    const int w = kWide * k;
    out.assign(size_t(w) * size_t(kHigh * k), kClear);
    auto whole = [&](const PosePicture& p, double down) {
        const int by = int(std::lround(down * k));
        for (int y = by; y < kHigh * k; ++y)
            for (int x = 0; x < w; ++x)
                if (const uint32_t v = p.at(x / k, (y - by) / k); v != kClear) out[size_t(y) * size_t(w) + size_t(x)] = v;
    };
    // As the game does: his legs, his body, his head, then his arms.
    for (int i = 0; i < 2; ++i) put(leg_, s.feet[i], i == 0, k, out);
    whole(body_, 0.0);
    whole(s.teeth >= 0.5 ? teeth_ : head_, s.nod);
    for (int i = 0; i < 2; ++i) {
        const Arm& a = s.arms[i];
        if (a.fist > 0.0) put(arm_, a.up, i == 0, k, out);
        else put({folded_, folded_, arm_.ways}, 0.0, i == 0, k, out);
    }
    for (int i = 0; i < 2; ++i) put_fist(s.arms[i], i == 0, k, out);
}

} // namespace ae
