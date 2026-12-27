// Asteroids Deluxe: varied rocks. The game has a single outline for its
// rocks, in three sizes, which turns at two speeds: 1/32 of a turn every 4
// frames one way, every 8 frames the other. Here each rock gets one of eight
// outlines (as they are or mirrored), its own direction and its own speed,
// drawn in place of the game's lines. The game does not know: the rocks keep
// their places, sizes and hits.
//
// Nothing is kept with the saved states: a rock's look comes from its place
// in the game's table and its speed, which it keeps all its life, and its
// angle from the frame count. A rewound game shows the same rocks, turning
// back; a replay too.

#include "core/astdelux.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace ae {

namespace {
constexpr float kPi = 3.14159265f;

// The outlines, in half units of a big rock, y up, turning around (0, 0),
// their centre of mass. Each covers the area of the game's own outline,
// within its reach (43 units, 46 at most), so that the hits look right.
struct Outline {
    int n;
    int8_t p[14][2];
};
constexpr Outline kOutlines[AsteroidsDeluxe::kRockShapes] = {
    // Notched on one side.
    {12, {{31, 5}, {69, 27}, {40, 65}, {8, 50}, {-30, 69}, {-64, 31}, {-49, -1}, {-64, -30}, {-26, -65}, {15, -55}, {40, -65}, {69, -27}}},
    // Long.
    {12, {{90, -6}, {67, 36}, {25, 33}, {-2, 56}, {-52, 48}, {-63, 21}, {-88, 6}, {-71, -37}, {-25, -33}, {6, -56}, {52, -48}, {60, -25}}},
    // A deep bite.
    {12, {{11, -9}, {75, 21}, {58, 54}, {18, 68}, {-13, 54}, {-43, 58}, {-63, 11}, {-50, -19}, {-56, -46}, {-9, -73}, {31, -63}, {65, -50}}},
    // Knobbly.
    {14, {{73, 10}, {43, 27}, {50, 57}, {10, 47}, {-13, 70}, {-50, 57}, {-46, 27}, {-73, 14}, {-60, -23}, {-36, -26}, {-43, -59}, {7, -69}, {23, -46}, {60, -42}}},
    // A wedge.
    {12, {{91, 6}, {51, 24}, {36, 54}, {-4, 50}, {-37, 76}, {-59, 50}, {-45, 10}, {-59, -20}, {-48, -67}, {-8, -56}, {25, -64}, {44, -31}}},
    // Notched all around.
    {13, {{69, 16}, {50, 58}, {20, 61}, {1, 35}, {-28, 64}, {-64, 38}, {-54, 6}, {-71, -20}, {-38, -59}, {4, -49}, {27, -66}, {63, -36}, {50, -10}}},
    // A block, split at a corner.
    {13, {{42, -8}, {67, -18}, {61, 33}, {36, 61}, {-5, 52}, {-43, 61}, {-62, 26}, {-53, -8}, {-65, -40}, {-34, -65}, {-12, -43}, {29, -65}, {58, -43}}},
    // Lopsided, with a horn.
    {12, {{58, 9}, {65, 47}, {27, 43}, {6, 71}, {-35, 60}, {-32, 29}, {-66, 19}, {-83, -36}, {-45, -29}, {-18, -60}, {23, -50}, {65, -57}}},
};

// The part of a line the generator draws: from 0 to 1023 on both axes (in
// picture units here). False: nothing of it.
bool cut(VectorLine& l) {
    constexpr float x_min = -float(AsteroidsDeluxe::kLeftX), x_max = x_min + 1023.0f;
    constexpr float y_max = float(AsteroidsDeluxe::kTopY), y_min = y_max - 1023.0f;
    float t0 = 0.0f, t1 = 1.0f;
    const float dx = l.x1 - l.x0, dy = l.y1 - l.y0;
    const float p[4] = {-dx, dx, -dy, dy}, q[4] = {l.x0 - x_min, x_max - l.x0, l.y0 - y_min, y_max - l.y0};
    for (int i = 0; i < 4; ++i) {
        if (p[i] == 0.0f) {
            if (q[i] < 0.0f) return false;
            continue;
        }
        if (p[i] < 0.0f) t0 = std::max(t0, q[i] / p[i]);
        else t1 = std::min(t1, q[i] / p[i]);
        if (t0 > t1) return false;
    }
    const float x = l.x0, y = l.y0;
    l.x0 = x + dx * t0;
    l.y0 = y + dy * t0;
    l.x1 = x + dx * t1;
    l.y1 = y + dy * t1;
    return true;
}
} // namespace

// A rock of the game: neither free, nor blowing up, nor a mine.
bool AsteroidsDeluxe::plain_rock(int object, uint8_t status) {
    return object < kRocks && status != 0 && !(status & 0xC0);
}

AsteroidsDeluxe::RockLook AsteroidsDeluxe::make_look(int object) const {
    // Mixed well (the last steps of MurmurHash3): the speeds are small numbers.
    uint32_t h = uint32_t(peek(uint16_t(kXSpeed + object))) | uint32_t(peek(uint16_t(kYSpeed + object))) << 8 |
                 uint32_t(object) << 16 | uint32_t(current_player()) << 24;
    h ^= h >> 16;
    h *= 0x85EBCA6Bu;
    h ^= h >> 13;
    h *= 0xC2B2AE35u;
    h ^= h >> 16;
    const uint8_t status = peek(uint16_t(kStatus + object));
    RockLook k;
    k.status = status;
    // Neighbours in the table (the rocks of a new wave, the two halves of a
    // hit one) never have the same outline.
    k.shape = object * 3 % kRockShapes;
    k.mirror = (h & 1) != 0;
    // Degrees a second: the smaller, the faster.
    const int size = status & 7;
    const float slow = size >= 4 ? 30.0f : size >= 2 ? 40.0f : 60.0f;
    const float fast = size >= 4 ? 130.0f : size >= 2 ? 180.0f : 260.0f;
    const float speed = slow + (fast - slow) * float(h >> 2 & 0x3FF) / 1023.0f;
    k.turn = (h & 2 ? 1.0f : -1.0f) * speed * kPi / 180.0f / float(kRefreshHz);
    k.phase = float(h >> 12 & 0xFFF) / 4096.0f * 2.0f * kPi;
    return k;
}

void AsteroidsDeluxe::update_looks() {
    const int player = history_[0].player;
    for (int r = 0; r < kRocks; ++r) {
        RockLook& k = looks_[size_t(r)];
        const uint8_t status = history_[0].status[size_t(r)];
        if (status & 0x80) continue; // blowing up: its look is that of its shards
        if (!plain_rock(r, status) || player < 0) {
            k = RockLook{};
            continue;
        }
        // Kept if a shield changes its speed; not on its first frames, which
        // the game may not have finished setting up.
        if (k.status != status || k.player != player || k.age < 2) {
            const int age = k.status == status && k.player == player ? k.age + 1 : 0;
            k = make_look(r);
            k.player = player;
            k.age = age;
        }
    }
}

float AsteroidsDeluxe::rock_angle(int rock, float alpha) const {
    const RockLook& k = looks_[size_t(rock)];
    const double a = double(k.phase) + double(k.turn) * (double(frames_) - 1.0 + double(alpha));
    return float(std::remainder(a, 2.0 * double(kPi)));
}

void AsteroidsDeluxe::add_rock(VectorList& out, int rock, float x, float y, float angle, float intensity, uint32_t origin) const {
    const RockLook& k = looks_[size_t(rock)];
    const Outline& o = kOutlines[k.shape];
    // Half the size, then half again (the game's three sizes: 43, 22, 12).
    const int size = k.status & 7;
    const float scale = 0.5f * (size >= 4 ? 1.0f : size >= 2 ? 0.5f : 0.27f);
    const float c = std::cos(angle) * scale, s = std::sin(angle) * scale;
    auto at = [&](int i) {
        const float px = k.mirror ? -float(o.p[i][0]) : float(o.p[i][0]), py = float(o.p[i][1]);
        return std::pair<float, float>{x + px * c - py * s, y - (px * s + py * c)};
    };
    auto from = at(o.n - 1);
    for (int i = 0; i < o.n; ++i) {
        const auto to = at(i);
        VectorLine l{from.first, from.second, to.first, to.second, intensity, 0xFFFFFF, origin};
        if (cut(l)) out.push_back(l);
        from = to;
    }
}

void AsteroidsDeluxe::vary_rocks(VectorList& lines, float alpha, bool smooth) const {
    if (!varied_rocks || !booted_ || lines.size() < shown_.size()) return;
    alpha = smooth ? std::clamp(alpha, 0.0f, 1.0f) : 1.0f;
    for (const Group& g : groups_) {
        if (g.end > shown_.size() || g.object >= kRocks) continue;
        const Places& p = history_[size_t(g.k)];
        const size_t obj = size_t(g.object);
        // The rocks of this group of lines: two just split from one share it.
        int rocks[kRocks], n = 0;
        bool other = false; // a mine, the ship, the saucer: the lines cannot be told apart
        if (!g.exact) {
            if (plain_rock(g.object, p.status[obj])) rocks[n++] = g.object;
        } else {
            for (int i = 0; i <= kSaucer; ++i) {
                uint8_t status = p.status[size_t(i)];
                // Hit within the frame, after the game drew it whole.
                if (g.k == 0 && (status & 0x80) && plain_rock(i, history_[1].status[size_t(i)])) status = history_[1].status[size_t(i)];
                if (status == 0 || (status & 0x80) || p.x[size_t(i)] >> 3 != p.x[obj] >> 3 || p.y[size_t(i)] >> 3 != p.y[obj] >> 3) continue;
                if (plain_rock(i, status)) rocks[n++] = i;
                else other = true;
            }
        }
        if (n == 0 || other) continue;
        // The game's outline goes, its explosion dots stay.
        float intensity = 0.0f;
        for (size_t j = g.begin; j < g.end; ++j) {
            const VectorLine& own = shown_[j];
            if (own.x0 == own.x1 && own.y0 == own.y1) continue;
            intensity = std::max(intensity, own.intensity);
            lines[j].intensity = 0.0f;
        }
        if (intensity <= 0.0f) continue;
        const uint32_t origin = shown_[g.begin].origin;
        for (int i = 0; i < n; ++i) {
            const int r = rocks[i];
            if (looks_[size_t(r)].status == 0) continue;
            Group own = g;
            own.object = r;
            float x = float(int(origin & 0xFFFF)), y = float(int(origin >> 16));
            if (smooth) group_place(own, alpha, x, y);
            float angle = rock_angle(r, alpha);
            if (!smooth) angle = std::round(angle / kSpinStep) * kSpinStep; // by the game's steps
            add_rock(lines, r, x - float(kLeftX), float(kTopY) - y, angle, intensity, origin);
        }
    }
}

} // namespace ae
