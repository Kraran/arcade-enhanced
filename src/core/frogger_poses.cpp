#include "core/frogger_poses.h"

#include <algorithm>
#include <cmath>

namespace ae {

namespace {

constexpr int kWide = FroggerPoses::kWide, kMargin = FroggerPoses::kMargin, kSide = Frogger::kSpriteSize;

bool frog(int c) { return c == 28 || (c >= 30 && c <= 33); }
bool turtle(int c) { return (c >= 13 && c <= 15) || c == 37 || c == 38; }
bool snake_head(int c) { return c == 44 || c == 46 || c == 48; }
bool snake_tail(int c) { return c == 45 || c == 47 || c == 49; }
bool jaws(int c) { return c == 26 || c == FroggerPoses::kJaws; }
bool otter(int c) { return c == 39 || c == 56; }
constexpr int kFly = 11, kLastRings = 38;

// Quarter turns to the right, from a frog that goes up.
int heading(int code, uint8_t flips) {
    if (code >= 31) return flips & 1 ? 1 : 3;
    return flips & 2 ? 2 : 0;
}

} // namespace

int FroggerPoses::length(int from, int to, int held) {
    if (from == to && !frog(from)) return 0; // (a frog may turn)
    if (frog(from) && frog(to)) return from == 32 || to == 32 ? 8 : 4; // on its way in the first page; a hop takes 8
    if (from == kNothing || to == kNothing) {
        const int other = from == kNothing ? to : from;
        return other == kFly || other == kLastRings ? 8 : 0;
    }
    const int most = std::clamp(held, 3, 16);
    if (turtle(from) && turtle(to)) return most;
    if ((snake_head(from) && snake_head(to)) || (snake_tail(from) && snake_tail(to))) return most;
    if ((jaws(from) && jaws(to)) || (otter(from) && otter(to))) return 8; // they bite at once
    const uint8_t a = uint8_t(from), b = uint8_t(to);
    if ((Frogger::is_drowning(a) && Frogger::is_drowning(b)) || (Frogger::is_crushed(a) && Frogger::is_crushed(b))) return most;
    return 0;
}

void FroggerPoses::clear() {
    ways_.clear();
    kept_.clear();
}

PosePicture FroggerPoses::picture(const Frogger& s, int code, uint8_t colour) const {
    PosePicture p{kWide, kWide, {}, {}};
    p.px.assign(size_t(kWide * kWide), 0);
    if (code == kNothing) return p;
    Frogger::Sprite sprite;
    sprite.code = uint8_t(code);
    for (int y = 0; y < kSide; ++y)
        for (int x = 0; x < kSide; ++x)
            if (const uint8_t dot = s.sprite_dot(sprite, x, y)) p.at(x + kMargin, y + kMargin) = 0xFF000000u | s.colour(colour, dot);
    return p;
}

const std::vector<uint32_t>& FroggerPoses::between(const Frogger& s, int from, uint8_t from_flips, int to, uint8_t flips, uint8_t colour, double u, int k) {
    if (k_ != k || kept_.size() > 1200) {
        kept_.clear();
        k_ = k;
    }
    const int step = int(std::lround(std::clamp(u, 0.0, 1.0) * kSteps));
    const int pair = (from + 1) << 7 | (to + 1);
    const uint64_t key = uint64_t(pair) << 24 | uint64_t(from_flips) << 20 | uint64_t(flips) << 16 | uint64_t(colour) << 8 | uint64_t(step);
    std::vector<uint32_t>& out = kept_[key];
    if (!out.empty()) return out;
    const double at = double(step) / kSteps;
    const int wide = kWide * k;

    const int turn = frog(from) && frog(to) ? ((heading(from, from_flips) - heading(to, flips) + 6) % 4) - 2 : 0; // -2 to 1 quarters away
    std::vector<uint32_t> plain;
    if (turn) {
        // Round its middle, already in its new pose.
        const PosePicture p = picture(s, to, colour);
        plain.assign(size_t(wide) * size_t(wide), 0);
        out.assign(plain.size(), 0);
        const double angle = turn * (1.0 - at) * 1.5707963267948966, c = std::cos(angle), d = std::sin(angle), middle = kMargin + 8.0;
        for (int y = 0; y < wide; ++y)
            for (int x = 0; x < wide; ++x) {
                const double px = (x + 0.5) / k - middle, py = (y + 0.5) / k - middle;
                int sx = int(std::floor(px * c + py * d + middle)), sy = int(std::floor(py * c - px * d + middle));
                if (sx < 0 || sy < 0 || sx >= kWide || sy >= kWide) continue;
                if (flips & 1) sx = kWide - 1 - sx;
                if (flips & 2) sy = kWide - 1 - sy;
                out[size_t(y) * size_t(wide) + size_t(x)] = p.at(sx, sy);
            }
        return out;
    }
    const PosePicture a = picture(s, from, colour), b = picture(s, to, colour);
    if (from == kNothing || to == kNothing) {
        // It grows from its middle, or shrinks to it.
        const PosePicture& p = from == kNothing ? b : a;
        const double size = std::max(from == kNothing ? at : 1.0 - at, 0.01), middle = kMargin + kSide / 2.0;
        plain.assign(size_t(wide) * size_t(wide), 0);
        for (int y = 0; y < wide; ++y)
            for (int x = 0; x < wide; ++x) {
                const int px = int(std::floor(((x + 0.5) / k - middle) / size + middle)), py = int(std::floor(((y + 0.5) / k - middle) / size + middle));
                if (px >= 0 && py >= 0 && px < kWide && py < kWide) plain[size_t(y) * size_t(wide) + size_t(x)] = p.at(px, py);
            }
    } else {
        auto known = ways_.find(pair);
        if (known == ways_.end()) known = ways_.emplace(pair, match_poses(a, b, 0, 1, 12.0)).first;
        blend_poses(a, b, known->second, at, 0, k, plain);
        for (uint32_t& p : plain)
            if (p) p |= 0xFF000000u;
    }
    if (!flips) {
        out = std::move(plain);
        return out;
    }
    out.resize(plain.size());
    for (int y = 0; y < wide; ++y)
        for (int x = 0; x < wide; ++x) out[size_t(y) * size_t(wide) + size_t(x)] = plain[size_t(flips & 2 ? wide - 1 - y : y) * size_t(wide) + size_t(flips & 1 ? wide - 1 - x : x)];
    return out;
}

// It comes from the left, behind the bank.
void FroggerPoses::emerge(const std::vector<uint32_t>& whole, double out, int k, std::vector<uint32_t>& cel) {
    const int wide = kWide * k, away = int(std::lround((kSide - out) * k));
    cel.assign(whole.size(), 0);
    for (int y = 0; y < wide; ++y)
        for (int x = kMargin * k; x + away < (kMargin + kSide) * k; ++x) cel[size_t(y) * size_t(wide) + size_t(x)] = whole[size_t(y) * size_t(wide) + size_t(x + away)];
}

} // namespace ae
