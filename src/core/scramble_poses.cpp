#include "core/scramble_poses.h"

#include <algorithm>
#include <cmath>

namespace ae {

namespace {

constexpr int kSide = Scramble::kSpriteSize, kWide = ScramblePoses::kWide, kMargin = ScramblePoses::kMargin;

bool ship(uint8_t c) { return c >= 39 && c <= 46; }
bool bomb(uint8_t c) { return c >= 33 && c <= 37; }
bool rocket(uint8_t c) { return c == 29 || c == 30; }
bool meteor(uint8_t c) { return c == 48 || (c >= 53 && c <= 55); }

uint32_t mixed(uint32_t a, uint32_t b, double much) {
    const uint32_t share = uint32_t(std::lround(std::clamp(much, 0.0, 1.0) * 256.0));
    uint32_t mean = 0;
    for (const int shift : {0, 8, 16}) mean |= (((a >> shift & 0xFF) * (256 - share) + (b >> shift & 0xFF) * share) >> 8) << shift;
    return mean | 0xFF000000u;
}

// A dot's own moment, 0 to 1, always the same.
double moment(int x, int y) {
    uint32_t h = uint32_t(x) * 374761393u + uint32_t(y) * 668265263u + 1013904223u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return double((h ^ (h >> 16)) & 0xFFFF) / 65535.0;
}

// A square of `size` pixels around x, y (of the drawing).
void put(std::vector<uint32_t>& out, int k, double x, double y, double size, uint32_t colour) {
    const double half = size / 2.0;
    const int x0 = int(std::lround((x - half + kMargin) * k)), x1 = int(std::lround((x + half + kMargin) * k));
    const int y0 = int(std::lround((y - half + kMargin) * k)), y1 = int(std::lround((y + half + kMargin) * k));
    for (int j = std::max(0, y0); j < std::min(kWide * k, y1); ++j)
        for (int i = std::max(0, x0); i < std::min(kWide * k, x1); ++i) out[size_t(j) * size_t(kWide * k) + size_t(i)] = colour;
}

} // namespace

int ScramblePoses::hold(const Scramble::Sprite& p) {
    if (ship(p.code) || meteor(p.code)) return 6;
    if (bomb(p.code)) return p.code <= 34 ? 5 : 9;
    if (rocket(p.code)) return 17;
    if (p.code >= 60 && p.code <= 62) return 17; // the ship's explosion
    if (p.code >= 56 && p.code <= 59) return p.colour == 4 ? 12 : 6; // a saucer's, a rocket's
    return 0;
}

ScramblePoses::Dots ScramblePoses::dots(const Scramble& s, uint8_t code, uint8_t flips) {
    Scramble::Sprite p;
    p.code = code;
    p.flips = flips;
    Dots d;
    for (int y = 0; y < kSide; ++y)
        for (int x = 0; x < kSide; ++x) d[size_t(y * kSide + x)] = s.sprite_dot(p, x, y);
    return d;
}

// The old drawing's dots go on and die one by one in the second part of the
// time, the new one's come one by one in the first, on their way to their place.
template <class There, class Still, class Seen, class Colour>
void ScramblePoses::flow(const Dots& a, const Dots& b, double u, int k, There there, Still still, Seen seen, Colour colour, std::vector<uint32_t>& out) {
    constexpr double kFade = 0.2;
    for (const bool now : {false, true}) // the new ones on top
        for (int y = 0; y < kSide; ++y)
            for (int x = 0; x < kSide; ++x) {
                const size_t at = size_t(y * kSide + x);
                const uint8_t dot = now ? b[at] : a[at];
                if (!dot) continue;
                if (still(x, y, at)) {
                    if (now || u < 0.5 || b[at]) put(out, k, x + 0.5, y + 0.5, 1.0, colour(dot, y));
                    continue;
                }
                const double own = moment(x, y);
                // The same dot dies in the order it came.
                const double size = now ? std::clamp((u - own * 0.4) / kFade, 0.0, 1.0) : std::clamp((0.6 + own * 0.4 - u) / kFade, 0.0, 1.0);
                if (size <= 0.0) continue;
                const Way way = there(x, y);
                const double part = now ? u - 1.0 : u;
                const double px = x + 0.5 + part * double(way.x), py = y + 0.5 + part * double(way.y);
                if (seen(px, py, y)) put(out, k, px, py, size, colour(dot, y));
            }
}

// The front of the ship. Its windows are three pixels apart: `turn`, 0 to 1, is
// how far they are on their way to the next one's place.
void ScramblePoses::nose(const Dots& now, double turn, uint32_t white, uint32_t red, uint32_t blue, int k, std::vector<uint32_t>& out) {
    struct Line {
        int row, first, last;
        double at, way; // a frame between two windows, and where it goes
        double blue;    // frames before this one are blue
    };
    static constexpr Line kLines[] = {{6, 3, 11, 5.0, 3.0, 5.0}, {7, 4, 10, 5.0, 3.0, 5.0}, {10, 3, 11, 6.0, -3.0, 6.0}};
    for (int y = 0; y < kSide; ++y)
        for (int x = 0; x < kSide; ++x) {
            const uint8_t dot = now[size_t(y * kSide + x)];
            if (dot && !(x < 3 && dot == 2)) put(out, k, x + 0.5, y + 0.5, 1.0, dot == 1 ? white : dot == 2 ? red : blue);
        }
    for (const Line& line : kLines)
        for (int i = line.first * k; i < (line.last + 1) * k; ++i) {
            const double x = (i + 0.5) / k, from = x - (line.at + line.way * turn);
            const double cell = std::floor(from / 3.0), inside = from - cell * 3.0;
            const double left = x - inside;
            const uint32_t c = inside < 1.0 ? mixed(blue, white, left - line.blue) : red;
            for (int j = 0; j < k; ++j) out[size_t((line.row + kMargin) * k + j) * size_t(kWide * k) + size_t(kMargin * k + i)] = c;
        }
}

// The bomb without its flame, as the first drawing has it, turned: the last one
// is that one a quarter turn on, the two between are rough.
void ScramblePoses::fall(const Dots& level, double u, uint8_t from, uint8_t to, uint32_t white, uint32_t blue, uint32_t red, int k, std::vector<uint32_t>& out) {
    struct Pose {
        double x, y, angle; // its middle; degrees from flat to nose down
    };
    static constexpr Pose kPoses[] = {{9.0, 8.5, 0.0}, {9.0, 8.5, 0.0}, {8.8, 8.6, 45.0}, {8.4, 8.6, 64.0}, {7.5, 9.0, 90.0}};
    const Pose &a = kPoses[from - 33], &b = kPoses[to - 33];
    const double x = a.x + (b.x - a.x) * u, y = a.y + (b.y - a.y) * u, angle = (a.angle + (b.angle - a.angle) * u) * 3.14159265358979 / 180.0;
    const double c = std::cos(angle), d = std::sin(angle);
    for (int j = 0; j < kWide * k; ++j)
        for (int i = 0; i < kWide * k; ++i) {
            const double dx = (i + 0.5) / k - kMargin - x, dy = (j + 0.5) / k - kMargin - y;
            const int sx = int(std::floor(dx * c + dy * d + kPoses[0].x)), sy = int(std::floor(dy * c - dx * d + kPoses[0].y));
            if (sx < 6 || sx >= kSide || sy < 0 || sy >= kSide) continue;
            if (const uint8_t dot = level[size_t(sy * kSide + sx)]) out[size_t(j) * size_t(kWide * k) + size_t(i)] = dot == 1 ? white : dot == 2 ? red : blue;
        }
}

bool ScramblePoses::between(const Scramble& s, uint8_t from, const Scramble::Sprite& p, double u, int k, std::vector<uint32_t>& out) {
    const uint8_t to = p.code;
    const bool same = (ship(from) && ship(to) && (from & 1) == (to & 1)) || (bomb(from) && bomb(to)) || (rocket(from) && rocket(to)) ||
                      (meteor(from) && meteor(to)) || (Scramble::is_blast(from) && Scramble::is_blast(to) && (from >= 60) == (to >= 60));
    if (!same || (p.flips && !Scramble::is_blast(to))) return false;
    out.assign(size_t(kWide * k) * size_t(kWide * k), 0);
    const Dots a = dots(s, from, p.flips), b = dots(s, to, p.flips);
    const auto colour = [&](uint8_t dot, int) { return 0xFF000000u | s.colour(p.colour, dot); };
    const auto none = [](int, int, size_t) { return false; };
    const auto all = [](double, double, int) { return true; };
    if (ship(to) && !(to & 1)) {
        // Four drawings for three steps: the same pace throughout here.
        const double turn = std::fmod((from - 40) / 2 + u, 4.0) / 4.0;
        const uint32_t red = colour(2, 0);
        nose(b, turn, colour(1, 0), red, colour(3, 0), k, out);
        const auto jet = [&](const Dots& d) { return d[3 * kSide] == 2; };
        const double length = 3.0 * ((jet(a) ? 1.0 - u : 0.0) + (jet(b) ? u : 0.0));
        for (const int row : {3, 8, 13})
            for (int j = 0; j < k; ++j)
                for (int i = 0; i < 3 * k; ++i)
                    if (const bool lit = i + 0.5 < length * k; lit || row == 8)
                        out[size_t((row + kMargin) * k + j) * size_t(kWide * k) + size_t(kMargin * k + i)] = lit ? red : colour(1, 0);
        return true;
    }
    if (ship(to)) { // its fins do not move
        flow(a, b, u, k, [](int, int) { return Way{-3.0f, 0.0f}; }, [&](int x, int, size_t at) { return x >= 13 && a[at] == b[at]; },
             [](double x, double, int) { return x <= 15.5; }, colour, out);
        return true;
    }
    if (bomb(to)) {
        // The flame, in the back of the first two drawings.
        const auto flame = [](Dots d, uint8_t code) {
            for (size_t i = 0; i < d.size(); ++i)
                if (code > 34 || i % kSide >= 6) d[i] = 0;
            return d;
        };
        flow(flame(a, from), flame(b, to), u, k, [](int, int) { return Way{-2.5f, 0.0f}; }, none, [](double x, double, int) { return x <= 6.5; }, colour, out);
        fall(dots(s, 33, 0), u, from, to, colour(1, 0), colour(3, 0), colour(2, 0), k, out);
        return true;
    }
    if (rocket(to)) {
        flow(a, b, u, k, [](int, int) { return Way{0.0f, 5.0f}; }, [&](int x, int y, size_t) { return y < 10 || x < 6 || x > 8; },
             [](double, double y, int) { return y >= 10.5; }, colour, out);
        return true;
    }
    if (meteor(to)) { // the farther behind its head, the faster
        std::array<double, size_t(kSide)> front;
        for (int y = 0; y < kSide; ++y) {
            front[size_t(y)] = kSide;
            for (int x = kSide; x-- > 0;)
                if (a[size_t(y * kSide + x)] || b[size_t(y * kSide + x)]) front[size_t(y)] = x;
        }
        flow(a, b, u, k, [](int x, int) { return Way{0.6f + 0.2f * float(x), 0.0f}; }, none,
             [&](double x, double, int y) { return x >= front[size_t(y)] + 0.25; }, colour, out);
        return true;
    }
    // An explosion; the ship's is in two halves, side by side.
    const double middle = to < 60 ? 8.0 : p.flips & 1 ? 16.0 : 0.0;
    const bool grows = to > from;
    flow(a, b, u, k,
         [&](int x, int y) {
             const float way = grows ? 0.22f : 0.1f;
             return Way{float(x + 0.5 - middle) * way, float(y - 7.5) * way};
         },
         none, all, colour, out);
    return true;
}

void ScramblePoses::blast(const Scramble& s, uint8_t from, uint8_t to, int upper, int lower, double u, int k, std::vector<uint32_t>& out) {
    out.assign(size_t(kWide * k) * size_t(kWide * k), 0);
    flow(dots(s, from, 0), dots(s, to, 0), u, k, [](int x, int y) { return Way{float(x - 7.5) * 0.22f, float(y - 7.5) * 0.22f}; },
         [](int, int, size_t) { return false; }, [](double, double, int) { return true; },
         [&](uint8_t dot, int y) { return 0xFF000000u | s.colour(y < 8 ? upper : lower, dot); }, out);
}

} // namespace ae
