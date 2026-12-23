#include "core/dkong_mario.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <iterator>
#include <utility>

namespace ae {

namespace {

constexpr double kQuarter = 1.5707963267948966;
constexpr double kShoulderX = 8.5, kShoulderY = 9.0; // in his drawing, facing left
constexpr size_t kSleeve = 8 * 16 + 5, kSkin = 9 * 16 + 1; // dots of those colours, in drawing 9

// His drawings: 0-2 walking, 3-6 on a ladder (from the back), 8-D with the
// hammer (three steps, the even ones with it up), E jumping, F landing, 78-79 dying.
bool on_ladder(int code) { return code >= 3 && code <= 6; }
bool with_hammer(int code) { return code >= 8 && code <= 0x0D; }
bool on_foot(int code) { return code <= 2 || (code >= 8 && code <= 0x0F); }
bool dying(int code) { return code == 0x78 || code == 0x79; }

// A pose: the drawing, with its flips where they matter; the hammer's place apart.
constexpr int kHammerPose = 0x200, kFlip = 0x80;
int pose_of(int code, bool flipped, bool upside_down) {
    if (with_hammer(code)) return kHammerPose | (code - 8) / 2;
    if (on_ladder(code)) return code | (flipped ? kFlip : 0);
    if (dying(code)) return 0x100 | (code & 1) | (flipped ? 2 : 0) | (upside_down ? 4 : 0);
    return code;
}
// Dying, head up in 78, to the right in 79, each turned over by its two flips:
// where his head is, in quarter turns clockwise, and which side of him we see.
int head_of(int pose) { return pose & 1 ? (pose & 2 ? 3 : 1) : (pose & 4 ? 2 : 0); }
bool turned_over(int pose) { return ((pose >> 1 ^ pose >> 2) & 1) != 0; }
bool same_kind(int a, int b) {
    auto kind = [](int pose) { return pose & 0x100 ? 2 : pose & kHammerPose ? 0 : on_ladder(pose & 0x7F) ? 1 : 0; };
    return kind(a) == kind(b);
}
// The drawing of a pose, with the hammer up or in front.
int drawing(int pose, bool front) { return pose & kHammerPose ? 8 + (pose & 3) * 2 + (front ? 1 : 0) : pose; }

PosePicture upright(const DonkeyKong& dk, const uint8_t* s) {
    PosePicture p{16, 16, std::vector<uint32_t>(256), {}};
    dk.sprite_upright(s, p.px.data(), DonkeyKongMario::kClear);
    return p;
}

} // namespace

double DonkeyKongMario::part(const Track& a, double t) { return std::clamp((t - a.start) / a.length, 0.0, 1.0); }

double DonkeyKongMario::swing(double t) const {
    const double p = part(swing_, t);
    return swing_from_ + (swing_.to - swing_from_) * p * p * (3.0 - 2.0 * p);
}

void DonkeyKongMario::update(const DonkeyKong& dk, const DonkeyKong::SpriteList& list) {
    const uint8_t* s = &list[size_t(kSlot) * 4];
    const int code = s[1] & 0x7F;
    const bool flipped = s[1] & 0x80;
    const double before = double(dk.frame_count()) - 1.0;
    prepare(dk);

    hammer_slot_ = -1;
    if (with_hammer(code)) {
        const int dx = code & 1 ? (flipped ? 16 : -16) : 0, dy = code & 1 ? 0 : -16;
        for (int i = 70; i <= 71; ++i) {
            const uint8_t* h = &list[size_t(i) * 4];
            if (h[0] && (h[1] & 0x7F) == (code & 1 ? 0x1F : 0x1E) && std::abs(h[0] - s[0] - dx) <= 3 &&
                std::abs(int(int8_t(uint8_t(h[3] - s[3]))) - dy) <= 3)
                hammer_slot_ = i;
        }
    }
    const int pose = pose_of(code, flipped, s[2] & 0x80);
    const bool mirror = flipped && on_foot(code);
    const int hands = with_hammer(code) ? code & 1 : 0;
    if (!valid_ || !s[0]) {
        pose_ = {pose, pose};
        swing_ = {hands, hands};
        swing_from_ = hands;
    } else {
        if (pose != pose_.to) {
            const bool spin = dying(code) && (pose_.to & 0x100) && turned_over(pose) == turned_over(pose_.to) &&
                              ((head_of(pose) - head_of(pose_.to)) & 1);
            const bool cut = mirror != mirror_ || !same_kind(pose, pose_.to) || (dying(code) && !spin);
            const int from = cut ? pose : pose_.to;
            pose_ = {from, pose, before, cut ? 0.01 : on_ladder(code) || dying(code) ? 8.0 : 3.0};
        }
        if (hands != swing_.to) {
            const bool cut = !with_hammer(code) || !with_hammer(code_);
            swing_from_ = cut ? double(hands) : swing(before);
            swing_ = {swing_.to, hands, before, cut ? 0.01 : kSwingFrames};
        }
    }
    mirror_ = mirror;
    code_ = code;
    valid_ = s[0] != 0;
}

PosePicture DonkeyKongMario::picture(const DonkeyKong& dk, int code) const {
    const uint8_t s[4] = {100, uint8_t(code), 2, 100}; // his colours
    return upright(dk, s);
}

const PoseWays& DonkeyKongMario::pair(const DonkeyKong& dk, int from, int to) {
    const int key = from << 8 | to;
    auto it = pairs_.find(key);
    if (it == pairs_.end()) it = pairs_.emplace(key, match_poses(picture(dk, from), picture(dk, to), kClear, 1, 10.0)).first;
    return it->second;
}

// The usual pairs made ahead, one a frame: none to work out in the middle of a game.
void DonkeyKongMario::prepare(const DonkeyKong& dk) {
    static constexpr std::pair<int, int> kUsual[] = {
        {0, 1}, {1, 0}, {0, 2}, {2, 0}, {1, 2}, {2, 1}, {0, 14}, {1, 14}, {2, 14}, {14, 15}, {14, 0}, {15, 0},
        {15, 1}, {15, 2}, {8, 10}, {10, 8}, {8, 12}, {12, 8}, {10, 12}, {12, 10}, {9, 11}, {11, 9}, {9, 13},
        {13, 9}, {11, 13}, {13, 11}, {3, 0x83}, {0x83, 3}, {3, 4}, {4, 0x83}, {4, 3}, {0x83, 4}, {4, 0x85}, {4, 5},
        {0x84, 5}, {0x84, 0x85}, {3, 0x84}, {0x83, 0x84}, {0x84, 3}, {0x84, 0x83}, {5, 3}, {5, 0x83}, {0x85, 3},
        {0x85, 0x83}, {3, 6}, {0x83, 6}, {6, 3}, {6, 0x83}, {0x86, 3}, {0x86, 0x83}, {5, 6}, {0x85, 6}};
    if (dk.booting() || prepared_ >= std::size(kUsual)) return;
    pair(dk, kUsual[prepared_].first, kUsual[prepared_].second);
    ++prepared_;
}

// The drawing's dot at x, y once its dots have gone the part u of their way.
uint32_t DonkeyKongMario::bent(const PosePicture& p, const PoseFlow& f, double u, double x, double y) {
    pose_source(f, u, x, y);
    const int px = int(std::floor(x)), py = int(std::floor(y));
    return px < 0 || px > 15 || py < 0 || py > 15 ? kClear : p.at(px, py);
}

// Everything is worked out facing left, and turned round as it is drawn.
void DonkeyKongMario::dot(double x, double y, int k, int fx, int fy, uint32_t v, std::vector<uint32_t>& out) const {
    if (v == kClear) return;
    const int w = DonkeyKong::kScreenWidth * k, h = DonkeyKong::kScreenHeight * k;
    const int px = int(std::lround(x * k)) + (mirror_ ? 16 * k - 1 - fx : fx);
    const int py = ((int(std::lround(y * k)) + fy) % h + h) % h;
    if (px >= 0 && px < w) out[size_t(py) * size_t(w) + size_t(px)] = v;
}

bool DonkeyKongMario::draw(const DonkeyKong& dk, double x, double y, double t, int k,
                           std::vector<uint32_t>& out) {
    if (!valid_ || !(on_foot(code_) || on_ladder(code_) || dying(code_))) return false;
    const double u = part(pose_, t);

    if (dying(code_)) { // a quarter turn every 8 frames, either way
        const bool late = u >= 0.5 || pose_.from == pose_.to;
        const int shown = late ? pose_.to : pose_.from;
        const double way = ((head_of(pose_.to) - head_of(pose_.from)) & 3) == 1 ? 1.0 : -1.0;
        const double angle = pose_.from == pose_.to ? 0.0 : (late ? u - 1.0 : u) * way * kQuarter;
        const uint8_t s[4] = {100, uint8_t(0x78 | (shown & 1) | (shown & 2 ? 0x80 : 0)), uint8_t(shown & 4 ? 0x82 : 2), 100};
        const PosePicture p = upright(dk, s);
        const double c = std::cos(angle), n = std::sin(angle);
        for (int fy = -4 * k; fy < 20 * k; ++fy)
            for (int fx = -4 * k; fx < 20 * k; ++fx) {
                const double dx = (fx + 0.5) / k - 8.0, dy = (fy + 0.5) / k - 8.0;
                const int px = int(std::floor(8.0 + dx * c + dy * n)), py = int(std::floor(8.0 + dy * c - dx * n));
                if (px >= 0 && px < 16 && py >= 0 && py < 16) dot(x, y, k, fx, fy, p.px[size_t(py * 16 + px)], out);
            }
        return true;
    }

    const double front = with_hammer(code_) ? swing(t) : 0.0; // the hammer: 0 up, 1 in front
    const bool swinging = front > 0.0 && front < 1.0;
    const int from = drawing(pose_.from, front > 0.0), to = drawing(pose_.to, front > 0.0);
    const bool late = u >= 0.5 || from == to;
    PosePicture base = picture(dk, late ? to : from);
    const uint32_t skin = picture(dk, 9).px[kSkin];
    if (swinging) // the arm is drawn apart, with the hammer: take the hand off
        for (size_t py = 7; py < 12; ++py)
            for (size_t px = 0; px < 4; ++px)
                if (base.px[py * 16 + px] == skin) base.px[py * 16 + px] = kClear;
    static const PoseFlow still{};
    const PoseFlow* flow = &still;
    double far = 0.0;
    if (from != to && u > 0.0 && u < 1.0) {
        const PoseWays& both = pair(dk, from, to);
        flow = late ? &both.back : &both.there;
        far = late ? 1.0 - u : u;
    }
    for (int fy = -k; fy < 17 * k; ++fy)
        for (int fx = -k; fx < 17 * k; ++fx) dot(x, y, k, fx, fy, bent(base, *flow, far, (fx + 0.5) / k, (fy + 0.5) / k), out);
    return true;
}

bool DonkeyKongMario::hammer_head(double t, double& x, double& y) const {
    if (!valid_ || hammer_slot_ < 0) return false;
    constexpr double kReach = 16.0;
    const double angle = swing(t) * kQuarter;
    x = kShoulderX - std::sin(angle) * kReach;
    y = kShoulderY - std::cos(angle) * kReach;
    if (mirror_) x = 16.0 - x;
    return true;
}

void DonkeyKongMario::draw_hammer(const DonkeyKong& dk, const DonkeyKong::SpriteList& list, double x, double y, double t,
                                  int k, std::vector<uint32_t>& out) const {
    if (!valid_ || hammer_slot_ < 0) return;
    const double front = swing(t);
    const double angle = front * kQuarter; // from above his head to before him
    const uint8_t colour = uint8_t(list[size_t(hammer_slot_) * 4 + 2] & 0x0F);
    const bool down = front >= 0.5;
    const uint8_t s[4] = {100, uint8_t(down ? 0x1F : 0x1E), colour, 100};
    PosePicture head = upright(dk, s);
    if (down && front < 1.0) // the marks of the blow, once it lands only
        for (size_t py = 0; py < 16; ++py)
            for (size_t px = 0; px < 16; ++px)
                if (py == 14 || (py > 10 && (px < 4 || px > 10))) head.px[py * 16 + px] = kClear;
    if (front > 0.0 && front < 1.0) {
        const PosePicture him = picture(dk, 9);
        const uint32_t sleeve = him.px[kSleeve], skin = him.px[kSkin];
        const double reach = 8.5 - 1.5 * front, ax = -std::sin(angle), ay = -std::cos(angle);
        for (int fy = -2 * k; fy < 14 * k; ++fy)
            for (int fx = -3 * k; fx < 13 * k; ++fx) {
                const double dx = (fx + 0.5) / k - kShoulderX, dy = (fy + 0.5) / k - kShoulderY;
                const double along = dx * ax + dy * ay, across = std::abs(dx * ay - dy * ax);
                if (std::hypot(along - reach, across) < 1.7) dot(x, y, k, fx, fy, skin, out);
                else if (along > 0.0 && along < reach - 1.0 && across < 1.4) dot(x, y, k, fx, fy, sleeve, out);
            }
    }
    const double turn = down ? angle - kQuarter : angle, c = std::cos(turn), n = std::sin(turn);
    const double hx = down ? -16.0 : 0.0, hy = down ? 0.0 : -16.0;
    for (int fy = -18 * k; fy < 17 * k; ++fy)
        for (int fx = -18 * k; fx < 17 * k; ++fx) {
            const double dx = (fx + 0.5) / k - kShoulderX, dy = (fy + 0.5) / k - kShoulderY;
            const int px = int(std::floor(kShoulderX + dx * c - dy * n - hx)), py = int(std::floor(kShoulderY + dx * n + dy * c - hy));
            if (px >= 0 && px < 16 && py >= 0 && py < 16) dot(x, y, k, fx, fy, head.px[size_t(py * 16 + px)], out);
        }
}

} // namespace ae
