#include "core/berzerk_poses.h"

#include "core/motion.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace ae {

namespace {

constexpr int kF = BerzerkPoses::kFactor;
constexpr uint16_t kFirst = 0x1000, kEnd = 0x13C8;

constexpr std::array<uint16_t, 6> kBirth = {0x1230, 0x1236, 0x123D, 0x1245, 0x124E, 0x1258};
constexpr std::array<uint16_t, 6> kBounce = {0x12A9, 0x126F, 0x127B, 0x1287, 0x1293, 0x129D};
constexpr uint16_t kFlat = kBounce[0], kRound = kBounce[5];

// A robot's burst is drawn on 16 x 17 pixels, the robot (8 x 11) at 4, 6.
constexpr int kBurstX = 4, kBurstY = 6;
constexpr int kLegs = 7; // a robot's first row of legs

// Where the dark eye is in a robot's visor (its left edge; 2 pixels wide, on
// the lit pixels 1 to 6). It goes round: out on the left, back by the right.
// 0x1112 has one lit pixel out of the visor, a slip in the ROM: its eye is
// between those of its neighbours.
double eye(uint16_t picture) {
    switch (picture) {
    case 0x10D1: case 0x1139: case 0x1147: return 3.0;
    case 0x10DE: return 2.0;
    case 0x10EB: case 0x1155: case 0x1162: return 1.0;
    case 0x1105: case 0x111F: case 0x112C: return 5.0;
    case 0x1112: return 4.0;
    default: return -1.0; // not seen: behind
    }
}
constexpr double kEyeRound = 8.0; // -1 is also 7

// A robot's legs, as its drawings have them: the left edge of each, a pixel
// wide, its rows, the last one being the foot (from, to; pixels).
struct Leg {
    double x, rows, foot0, foot1;
};
struct Legs {
    Leg left, right;
};
Legs legs(uint16_t picture) {
    switch (picture) {
    case 0x1139: return {{2, 5, 1, 3}, {5, 3, 5, 7}};
    case 0x1147: return {{2, 3, 1, 3}, {5, 5, 5, 7}};
    case 0x117C: return {{2, 5, 1, 3}, {5, 3, 5, 7}};
    case 0x118A: return {{2, 3, 1, 3}, {5, 5, 5, 7}};
    case 0x1155: return {{2, 4, 1, 3}, {5, 4, 4, 6}};
    case 0x1162: return {{3, 4, 2, 4}, {4, 4, 3, 5}};
    case 0x112C: return {{2, 4, 2, 4}, {5, 4, 5, 7}};
    case 0x111F: return {{3, 4, 3, 5}, {4, 4, 4, 6}};
    default: return {{2, 4, 1, 3}, {5, 4, 5, 7}};
    }
}

double smooth(double u) { return u * u * (3.0 - 2.0 * u); }

void put(BerzerkPoses::Cel& c, int x, int y, uint8_t a) {
    x -= c.x;
    y -= c.y;
    if (x < 0 || y < 0 || x >= c.w || y >= c.h) return;
    uint8_t& p = c.a[size_t(y) * size_t(c.w) + size_t(x)];
    p = std::max(p, a);
}

BerzerkPoses::Cel blank(int x, int y, int w, int h) { // in game pixels
    BerzerkPoses::Cel c{w * kF, h * kF, x * kF, y * kF, {}};
    c.a.assign(size_t(c.w) * size_t(c.h), 0);
    return c;
}

} // namespace

void BerzerkPoses::prepare(const Berzerk& b) {
    if (!rom_.empty()) return;
    rom_.resize(size_t(kEnd - kFirst));
    for (size_t i = 0; i < rom_.size(); ++i) rom_[i] = b.peek(uint16_t(kFirst + i));
    // The tables of the animations: a robot looking round, a burst, Otto.
    auto word = [&](uint16_t a) { return uint16_t(rom_[size_t(a - kFirst)] << 8 | rom_[size_t(a - kFirst + 1)]); };
    ready_ = word(0x1000) == 0x10D1 && word(0x100E) == 0x1112 && word(0x103B) == 0x1198 && word(0x120B) == 0x122E &&
             word(0x1217) == 0x12A7 && word(0x1221) == 0x129D;
}

BerzerkPoses::Kind BerzerkPoses::kind(uint16_t p) {
    if (p >= 0x1089 && p < 0x10D1) return Kind::Player;
    if (p >= 0x10D1 && p < 0x1198) return Kind::Robot;
    if (p >= 0x1198 && p <= kBurstLast) return Kind::Burst;
    if (p >= 0x1230 && p < 0x12B0) return Kind::Otto;
    if (p >= 0x12BE && p < 0x1309) return Kind::Dying;
    if (p >= 0x1309 && p < kEnd) return Kind::Player;
    return Kind::Other;
}

int BerzerkPoses::drop(const Berzerk& b, uint16_t p) {
    if (kind(p) != Kind::Otto || !(b.peek(uint16_t(p - 2)) & 0x80)) return 0;
    return ((b.peek(uint16_t(p - 2)) & 0x7F) << 8 | b.peek(uint16_t(p - 1))) / 32; // 32 bytes a line
}

const BerzerkPoses::Drawing& BerzerkPoses::drawing(uint16_t picture) {
    const auto it = drawings_.find(picture);
    if (it != drawings_.end()) return it->second;
    Drawing d;
    const size_t at = size_t(picture - kFirst);
    if (picture >= kFirst && at + 2 < rom_.size()) {
        const int bytes = rom_[at], rows = rom_[at + 1];
        if (bytes >= 1 && bytes <= 2 && rows >= 1 && rows <= 24 && at + 2 + size_t(bytes * rows) <= rom_.size()) {
            d.w = bytes * 8;
            d.h = rows;
            d.on.resize(size_t(d.w * d.h));
            for (int y = 0; y < d.h; ++y)
                for (int x = 0; x < d.w; ++x) d.on[size_t(y * d.w + x)] = rom_[at + 2 + size_t(y * bytes + x / 8)] >> (7 - x % 8) & 1;
        }
    }
    return drawings_.emplace(picture, std::move(d)).first->second;
}

// Bent from one drawing into the other (pose_morph.h), with a margin of a pixel
// all round.
BerzerkPoses::Cel BerzerkPoses::bent(uint16_t from, uint16_t to, double u) {
    const Drawing &a = drawing(from), &b = drawing(to);
    const int w = std::max(a.w, b.w) + 2, h = std::max(a.h, b.h) + 2;
    PosePicture pa{w, h, std::vector<uint32_t>(size_t(w * h)), {}}, pb = pa;
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            pa.at(x, y) = a.at(x - 1, y - 1);
            pb.at(x, y) = b.at(x - 1, y - 1);
        }
    const auto key = std::make_pair(from, to);
    auto it = ways_.find(key);
    if (it == ways_.end()) it = ways_.emplace(key, match_poses(pa, pb, 0, 1, 0.0)).first;
    std::vector<uint32_t> px;
    blend_poses(pa, pb, it->second, u, 0, kF, px);
    Cel c = blank(-1, -1, w, h);
    for (size_t i = 0; i < px.size(); ++i) c.a[i] = px[i] ? 255 : 0;
    return c;
}

BerzerkPoses::Cel BerzerkPoses::robot(uint16_t from, uint16_t to, double u) {
    const Drawing& b = drawing(to);
    Cel c = blank(-1, 0, 10, 13);
    auto fine = [&](double p, double q) { return int(std::lround((p + (q - p) * u) * kF)); };
    auto draw = [&](const Leg& l, const Leg& m) {
        const int x = fine(l.x, m.x), end = kLegs * kF + fine(l.rows, m.rows);
        for (int y = kLegs * kF; y < end; ++y) {
            const bool foot = y >= end - kF;
            const int x0 = foot ? fine(l.foot0, m.foot0) : x, x1 = foot ? fine(l.foot1, m.foot1) : x + kF;
            for (int i = x0; i < x1; ++i) put(c, i, y, 255);
        }
    };
    const Legs l = legs(from), m = legs(to);
    draw(l.left, m.left);
    draw(l.right, m.right);
    // The body never changes; its second row is the visor.
    for (int y = 0; y < kLegs * kF; ++y)
        for (int x = 0; x < 8 * kF; ++x)
            if (y / kF != 1 && b.at(x / kF, y / kF)) put(c, x, y, 255);
    // The eye, by the shorter way round, in the direction it scans when both are.
    const double e0 = eye(from);
    double way = std::remainder(eye(to) - e0, kEyeRound);
    if (way >= kEyeRound / 2.0) way -= kEyeRound;
    double e = e0 + way * u;
    for (const double turn : {0.0, kEyeRound, -kEyeRound})
        if (e + turn >= -1.0 && e + turn <= 7.0) {
            e += turn;
            break;
        }
    for (int x = kF; x < 7 * kF; ++x) {
        const double at = (x + 0.5) / kF;
        if (at < e || at >= e + 2.0)
            for (int y = kF; y < 2 * kF; ++y) put(c, x, y, 255);
    }
    return c;
}

// Evil Otto growing, or flattening on the ground: the outline of one drawing
// into that of the other, the same part of the height for both. The eyes stay
// under the top; the smile closes as Otto flattens.
BerzerkPoses::Cel BerzerkPoses::ball(uint16_t from, uint16_t to, double u) {
    struct Outline {
        int top = 0, rows = 0;
        std::vector<std::pair<int, int>> span; // each row, from the top
    };
    auto outline = [&](uint16_t picture) {
        const Drawing& d = drawing(picture);
        Outline o;
        for (int y = 0; y < d.h; ++y) {
            int x0 = -1, x1 = -1;
            for (int x = 0; x < d.w; ++x)
                if (d.at(x, y)) x1 = x + 1, x0 = x0 < 0 ? x : x0;
            if (x0 < 0) continue;
            if (o.span.empty()) o.top = y;
            o.span.push_back({x0, x1});
        }
        o.rows = int(o.span.size());
        return o;
    };
    const Outline a = outline(from), b = outline(to);
    auto mean = [&](double p, double q) { return p + (q - p) * u; };
    auto grown = [](uint16_t p) { return std::find(kBirth.begin(), kBirth.end(), p) == kBirth.end(); };
    const double eyes = mean(grown(from), grown(to)), smile = mean(grown(from) && from != kFlat, grown(to) && to != kFlat);
    const double top = mean(a.top, b.top), rows = mean(a.rows, b.rows);
    Cel c = blank(0, 0, 8, 8);
    if (!a.rows || !b.rows) return c;
    for (int y = 0; y < c.h; ++y) {
        const double under = (y + 0.5) / kF - top, part = under / rows;
        if (part <= 0.0 || part >= 1.0) continue;
        const auto &p = a.span[size_t(part * a.rows)], &q = b.span[size_t(part * b.rows)];
        const double x0 = mean(p.first, q.first), x1 = mean(p.second, q.second);
        for (int x = 0; x < c.w; ++x) {
            const double at = (x + 0.5) / kF;
            if (at < x0 || at >= x1) continue;
            const int col = x / kF;
            if ((col == 2 || col == 5) && std::abs(under - 2.5) < 0.5 * eyes) continue;
            const double mouth = col == 1 || col == 6 ? 5.5 : col >= 2 && col <= 5 ? 6.5 : -9.0;
            if (std::abs(part * 8.0 - mouth) < 0.5 * smile) continue;
            c.a[size_t(y * c.w + x)] = 255;
        }
    }
    return c;
}

// Each bit of a burst comes from one of the drawing before, those going
// outwards first; there are more and more of them, so one may split. The last
// ones fly on and fade.
BerzerkPoses::Cel BerzerkPoses::burst(uint16_t from, uint16_t to, double u) {
    const Drawing &a = drawing(from), &b = drawing(to);
    const bool was_robot = kind(from) == Kind::Robot, ends = to == kBurstLast;
    const int ax = was_robot ? kBurstX : 0, ay = was_robot ? kBurstY : 0;
    constexpr int kSide = 64; // a place as one number, x and y from -16
    constexpr double kMidX = 8.0, kMidY = 9.0;
    auto place = [](int x, int y) { return (y + 16) * kSide + x + 16; };
    const auto key = std::make_pair(from, to);
    auto it = flights_.find(key);
    if (it == flights_.end()) {
        std::vector<std::pair<int, int>> bits, goals;
        for (int y = 0; y < a.h; ++y)
            for (int x = 0; x < a.w; ++x)
                if (a.at(x, y)) bits.push_back({x + ax, y + ay});
        for (int y = 0; y < b.h; ++y)
            for (int x = 0; x < b.w; ++x)
                if (b.at(x, y)) goals.push_back({x, y});
        std::vector<std::pair<int, int>> flights;
        if (ends) {
            for (const auto& p : bits)
                flights.push_back({place(p.first, p.second), place(int(std::lround(p.first + (p.first + 0.5 - kMidX) * 0.35)),
                                                                   int(std::lround(p.second + (p.second + 0.5 - kMidY) * 0.35)))});
        } else if (!bits.empty() && !goals.empty()) {
            const bool fewer = goals.size() < bits.size();
            const auto &few = fewer ? goals : bits, &many = fewer ? bits : goals;
            const size_t copies = (many.size() + few.size() - 1) / few.size();
            std::vector<std::vector<double>> cost(many.size(), std::vector<double>(few.size() * copies));
            for (size_t i = 0; i < many.size(); ++i)
                for (size_t j = 0; j < cost[i].size(); ++j) {
                    const auto &m = many[i], &f = few[j % few.size()];
                    const double dx = m.first - f.first, dy = m.second - f.second;
                    cost[i][j] = dx * dx + dy * dy + (j < few.size() ? 0.0 : 1e4); // everyone once first
                }
            const std::vector<int> way = min_cost_assignment(cost);
            for (size_t i = 0; i < many.size(); ++i) {
                const auto &m = many[i], &f = few[size_t(way[i]) % few.size()];
                const auto &p = fewer ? m : f, &q = fewer ? f : m;
                flights.push_back({place(p.first, p.second), place(q.first, q.second)});
            }
        }
        it = flights_.emplace(key, std::move(flights)).first;
    }
    Cel c = blank(-4, -4, 24, 28);
    const uint8_t lit = ends ? uint8_t(std::lround(255.0 * (1.0 - u))) : uint8_t(255);
    for (const auto& [p, q] : it->second) {
        const double x = (p % kSide) * (1.0 - u) + (q % kSide) * u - 16.0, y = (p / kSide) * (1.0 - u) + (q / kSide) * u - 16.0;
        const int fx = int(std::lround(x * kF)), fy = int(std::lround(y * kF));
        for (int j = 0; j < kF; ++j)
            for (int i = 0; i < kF; ++i) put(c, fx + i, fy + j, lit);
    }
    return c;
}

BerzerkPoses::Cel BerzerkPoses::faded(uint16_t from, uint16_t to, double u) {
    const Drawing &a = drawing(from), &b = drawing(to);
    Cel c = blank(0, 0, std::max(a.w, b.w), std::max(a.h, b.h));
    for (int y = 0; y < c.h; ++y)
        for (int x = 0; x < c.w; ++x)
            c.a[size_t(y * c.w + x)] =
                uint8_t(std::lround(255.0 * ((a.at(x / kF, y / kF) ? 1.0 - u : 0.0) + (b.at(x / kF, y / kF) ? u : 0.0))));
    return c;
}

const BerzerkPoses::Cel& BerzerkPoses::between(uint16_t from, uint16_t to, double u) {
    const Kind k = kind(to), was = kind(from);
    int step = int(std::lround(std::clamp(u, 0.0, 1.0) * kSteps));
    // Nothing between two things that have nothing in common.
    const bool related = k == was ? k != Kind::Other : k == Kind::Burst && was == Kind::Robot;
    if (!related || from == to) from = to, step = kSteps;
    const auto key = std::make_tuple(from, to, step);
    const auto it = cels_.find(key);
    if (it != cels_.end()) return it->second;
    const double v = double(step) / kSteps;
    Cel c;
    if (!ready_ || k == Kind::Other) c = faded(to, to, 1.0);
    else if (k == Kind::Robot) c = robot(from, to, v);
    else if (k == Kind::Burst) c = burst(from, to, v);
    else if (k == Kind::Dying) c = faded(from, to, v);
    else if (k == Kind::Otto) c = ball(from, to, v);
    else c = bent(from, to, v);
    return cels_.emplace(key, std::move(c)).first->second;
}

int BerzerkPoses::otto_step(uint16_t picture, int last) {
    for (int i = 0; i < int(kBirth.size()); ++i)
        if (kBirth[size_t(i)] == picture) return i - kOttoBirth;
    int height = 0;
    for (int i = 0; i < int(kBounce.size()); ++i)
        if (kBounce[size_t(i)] == picture) height = i;
    if (last < -kOttoBirth) return height;
    if (last < 0) last = -1;
    // The next step with this drawing: on the way up or on the way down.
    for (int s = last; ; ++s) {
        const int r = s < 0 ? -1 : s % kOttoPeriod;
        if (r == height || (r > kOttoTop && kOttoPeriod - r == height)) return s;
    }
}

namespace {
// How long Otto stays on the ground, flattening and rounding again: this much
// of a step on each side.
constexpr double kGround = 0.4;
double from_ground(double step) { // the steps to the nearest time on the ground
    if (step <= 0.0) return 0.0;
    const double r = std::fmod(step, double(BerzerkPoses::kOttoPeriod));
    return std::min(r, BerzerkPoses::kOttoPeriod - r);
}
} // namespace

double BerzerkPoses::otto_drop(double step) {
    const double s = from_ground(step);
    if (step <= 0.0 || s <= kGround) return kOttoFall;
    // The game's heights at each step, a smooth curve through them, slower and
    // slower to the top.
    static constexpr std::array<double, 6> at = {kGround, 1, 2, 3, 4, 5}, height = {0, 16, 24, 28, 30, 32};
    static constexpr std::array<double, 6> slope = {38.0, 13.0, 5.6, 2.8, 1.9, 0.0}; // per step
    size_t i = 0;
    while (i + 2 < at.size() && s >= at[i + 1]) ++i;
    const double w = at[i + 1] - at[i], u = std::clamp((s - at[i]) / w, 0.0, 1.0), v = 1.0 - u;
    const double h = height[i] * v * v * (1 + 2 * u) + height[i + 1] * u * u * (3 - 2 * u) + w * (slope[i] * u * v * v - slope[i + 1] * u * u * v);
    return kOttoFall - h;
}

const BerzerkPoses::Cel& BerzerkPoses::otto(double step, double& y) {
    y = otto_drop(step);
    if (step < 0.0) {
        const double at = std::max(step + kOttoBirth, 0.0);
        const int i = std::min(int(at), kOttoBirth - 1);
        const uint16_t next = i + 1 < kOttoBirth ? kBirth[size_t(i + 1)] : kFlat;
        return between(kBirth[size_t(i)], next, at - i);
    }
    const double s = from_ground(step);
    return s >= kGround ? between(kRound, kRound, 1.0) : between(kFlat, kRound, smooth(s / kGround));
}

} // namespace ae
