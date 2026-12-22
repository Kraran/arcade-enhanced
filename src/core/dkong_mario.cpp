#include "core/dkong_mario.h"

#include "core/motion.h"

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

DonkeyKongMario::Picture DonkeyKongMario::picture(const DonkeyKong& dk, int code) const {
    const uint8_t s[4] = {100, uint8_t(code), 2, 100}; // his colours
    Picture p;
    dk.sprite_upright(s, p.data(), kClear);
    return p;
}

// The dots of the smaller drawing each go to a dot of the other, the shortest
// ways and the same colour first; then again, each now also wanting to go as
// its neighbours do, so that a foot moves as one.
DonkeyKongMario::Pair DonkeyKongMario::match(const Picture& a, const Picture& b) {
    constexpr double kOtherColour = 10.0;
    std::vector<int> dots_a, dots_b;
    for (int i = 0; i < 256; ++i) {
        if (a[size_t(i)] != kClear) dots_a.push_back(i);
        if (b[size_t(i)] != kClear) dots_b.push_back(i);
    }
    Pair result;
    if (dots_a.empty() || dots_b.empty()) return result;
    const bool swapped = dots_a.size() > dots_b.size();
    const std::vector<int>& few = swapped ? dots_b : dots_a;
    const std::vector<int>& many = swapped ? dots_a : dots_b;
    const Picture& few_picture = swapped ? b : a;
    const Picture& many_picture = swapped ? a : b;

    auto smooth = [](Flow& f, std::array<bool, 256>& known, const Picture& p, int passes, bool fill) {
        for (int pass = 0; pass < passes; ++pass) {
            Flow next = f;
            std::array<bool, 256> now = known;
            for (int y = 0; y < 16; ++y)
                for (int x = 0; x < 16; ++x) {
                    const size_t at = size_t(y * 16 + x);
                    if (fill && known[at]) continue;
                    float w = 0.0f, sx = 0.0f, sy = 0.0f;
                    for (int v = std::max(0, y - 1); v <= std::min(15, y + 1); ++v)
                        for (int u = std::max(0, x - 1); u <= std::min(15, x + 1); ++u) {
                            const size_t q = size_t(v * 16 + u);
                            if (!known[q]) continue;
                            const float weight = q == at ? 2.0f : p[q] == p[at] ? 1.0f : 0.35f;
                            w += weight;
                            sx += weight * f.x[q];
                            sy += weight * f.y[q];
                        }
                    if (w <= 0.0f) continue;
                    next.x[at] = sx / w;
                    next.y[at] = sy / w;
                    now[at] = true;
                }
            f = next;
            known = now;
        }
    };

    Flow flow;
    std::vector<int> way;
    std::vector<std::vector<double>> cost(few.size(), std::vector<double>(many.size()));
    for (int round = 0; round < 4; ++round) {
        for (size_t i = 0; i < few.size(); ++i)
            for (size_t j = 0; j < many.size(); ++j) {
                const size_t from = size_t(few[i]), to = size_t(many[j]);
                const double dx = many[j] % 16 - few[i] % 16, dy = many[j] / 16 - few[i] / 16;
                const double ex = dx - double(flow.x[from]), ey = dy - double(flow.y[from]);
                const double far = dx * dx + dy * dy, apart = ex * ex + ey * ey;
                cost[i][j] = (round ? 0.35 * far + apart : far) + (few_picture[from] == many_picture[to] ? 0.0 : kOtherColour);
            }
        way = min_cost_assignment(cost);
        std::array<bool, 256> known{};
        flow = {};
        for (size_t i = 0; i < few.size(); ++i) {
            const size_t from = size_t(few[i]);
            const int to = many[size_t(way[i])];
            flow.x[from] = float(to % 16 - few[i] % 16);
            flow.y[from] = float(to / 16 - few[i] / 16);
            known[from] = true;
        }
        smooth(flow, known, few_picture, 2, false);
        if (round == 3) smooth(flow, known, few_picture, 16, true);
    }
    Flow back;
    std::array<bool, 256> known{};
    for (size_t i = 0; i < few.size(); ++i) {
        const int to = many[size_t(way[i])];
        back.x[size_t(to)] = float(few[i] % 16 - to % 16);
        back.y[size_t(to)] = float(few[i] / 16 - to / 16);
        known[size_t(to)] = true;
    }
    smooth(back, known, many_picture, 2, false);
    smooth(back, known, many_picture, 16, true);
    result.there = swapped ? back : flow;
    result.back = swapped ? flow : back;
    return result;
}

const DonkeyKongMario::Pair& DonkeyKongMario::pair(const DonkeyKong& dk, int from, int to) {
    const int key = from << 8 | to;
    auto it = pairs_.find(key);
    if (it == pairs_.end()) it = pairs_.emplace(key, match(picture(dk, from), picture(dk, to))).first;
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
uint32_t DonkeyKongMario::bent(const Picture& p, const Flow& f, double u, double x, double y) {
    double sx = x, sy = y;
    if (u > 0.0)
        for (int round = 0; round < 6; ++round) {
            const double gx = std::clamp(sx - 0.5, 0.0, 14.999), gy = std::clamp(sy - 0.5, 0.0, 14.999);
            const size_t at = size_t(int(gy) * 16 + int(gx));
            const double a = gx - int(gx), b = gy - int(gy);
            auto mean = [&](const std::array<float, 256>& v) {
                return (double(v[at]) * (1 - a) + double(v[at + 1]) * a) * (1 - b) +
                       (double(v[at + 16]) * (1 - a) + double(v[at + 17]) * a) * b;
            };
            const double nx = x - u * mean(f.x), ny = y - u * mean(f.y);
            sx = (sx + nx) / 2.0;
            sy = (sy + ny) / 2.0;
        }
    const int px = int(std::floor(sx)), py = int(std::floor(sy));
    return px < 0 || px > 15 || py < 0 || py > 15 ? kClear : p[size_t(py * 16 + px)];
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
        Picture p;
        dk.sprite_upright(s, p.data(), kClear);
        const double c = std::cos(angle), n = std::sin(angle);
        for (int fy = -4 * k; fy < 20 * k; ++fy)
            for (int fx = -4 * k; fx < 20 * k; ++fx) {
                const double dx = (fx + 0.5) / k - 8.0, dy = (fy + 0.5) / k - 8.0;
                const int px = int(std::floor(8.0 + dx * c + dy * n)), py = int(std::floor(8.0 + dy * c - dx * n));
                if (px >= 0 && px < 16 && py >= 0 && py < 16) dot(x, y, k, fx, fy, p[size_t(py * 16 + px)], out);
            }
        return true;
    }

    const double front = with_hammer(code_) ? swing(t) : 0.0; // the hammer: 0 up, 1 in front
    const bool swinging = front > 0.0 && front < 1.0;
    const int from = drawing(pose_.from, front > 0.0), to = drawing(pose_.to, front > 0.0);
    const bool late = u >= 0.5 || from == to;
    Picture base = picture(dk, late ? to : from);
    const uint32_t skin = picture(dk, 9)[kSkin];
    if (swinging) // the arm is drawn apart, with the hammer: take the hand off
        for (size_t py = 7; py < 12; ++py)
            for (size_t px = 0; px < 4; ++px)
                if (base[py * 16 + px] == skin) base[py * 16 + px] = kClear;
    static const Flow still{};
    const Flow* flow = &still;
    double far = 0.0;
    if (from != to && u > 0.0 && u < 1.0) {
        const Pair& both = pair(dk, from, to);
        flow = late ? &both.back : &both.there;
        far = late ? 1.0 - u : u;
    }
    for (int fy = -k; fy < 17 * k; ++fy)
        for (int fx = -k; fx < 17 * k; ++fx) dot(x, y, k, fx, fy, bent(base, *flow, far, (fx + 0.5) / k, (fy + 0.5) / k), out);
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
    Picture head;
    dk.sprite_upright(s, head.data(), kClear);
    if (down && front < 1.0) // the marks of the blow, once it lands only
        for (size_t py = 0; py < 16; ++py)
            for (size_t px = 0; px < 16; ++px)
                if (py == 14 || (py > 10 && (px < 4 || px > 10))) head[py * 16 + px] = kClear;
    if (front > 0.0 && front < 1.0) {
        const Picture him = picture(dk, 9);
        const uint32_t sleeve = him[kSleeve], skin = him[kSkin];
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
            if (px >= 0 && px < 16 && py >= 0 && py < 16) dot(x, y, k, fx, fy, head[size_t(py * 16 + px)], out);
        }
}

} // namespace ae
