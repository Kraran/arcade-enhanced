#include "core/dkong_things.h"

#include <algorithm>
#include <cmath>

namespace ae {

namespace {

constexpr double kThirdOfHalfTurn = 1.0471975511966; // a wheel's step, its bar the same after three
constexpr double kOtherColour = 10.0;

bool is_wheel(int code) { return code >= 0x50 && code <= 0x52; }

// The drawings that follow one another, and the frames from one to the next
// (0: not one of them). Facing the other way is another thing, but for Pauline
// under Kong's arm, who kicks from side to side.
double frames_between(int a, int b) {
    const int from = a & 0x7F, to = b & 0x7F;
    if (from == 0x14 && to == 0x14) return a != b ? 6.0 : 0.0;
    if ((a ^ b) & 0x80 || from == to) return 0.0;
    auto both = [&](int first, int last) { return from >= first && from <= last && to >= first && to <= last; };
    if (both(0x11, 0x12)) return 8.0;                       // Pauline
    if (both(0x3B, 0x3C)) return 8.0;                       // the springs
    if (both(0x3D, 0x3E) || both(0x4D, 0x4E)) return 4.0;   // the fireballs
    if (both(0x40, 0x43)) return 4.0;                       // the fire on the drum
    if (is_wheel(from) && is_wheel(to)) return 32.0;
    return 0.0;
}
// The ways to have, each good both ways; the drawings facing left.
constexpr std::pair<int, int> kPairs[] = {{0x11, 0x12}, {0x14, 0x94}, {0x3B, 0x3C}, {0x3D, 0x3E}, {0x4D, 0x4E}, {0x40, 0x41},
                                          {0x40, 0x42}, {0x40, 0x43}, {0x41, 0x42}, {0x41, 0x43}, {0x42, 0x43}};

PosePicture upright(const DonkeyKong& dk, int code, int colour) {
    const uint8_t s[4] = {100, uint8_t(code), uint8_t(colour), 100};
    PosePicture p{16, 16, std::vector<uint32_t>(256), {}};
    dk.sprite_upright(s, p.px.data(), DonkeyKongThings::kClear);
    return p;
}

} // namespace

double DonkeyKongThings::way(int i, double t) const {
    const Track& a = tracks_[size_t(i)];
    return std::clamp((t - a.start) / a.length, 0.0, 1.0);
}

// The ways worked out once, on another thread, while the game shows its title.
void DonkeyKongThings::prepare(const DonkeyKong& dk) {
    if (dk.booting() || prepared_) return;
    prepared_ = true;
    std::vector<std::pair<PosePicture, PosePicture>> pictures;
    for (const auto& [a, b] : kPairs) pictures.emplace_back(upright(dk, a, 1), upright(dk, b, 1));
    making_ = std::async(std::launch::async, [pictures = std::move(pictures)] {
        Ways made;
        size_t at = 0;
        for (const auto& [a, b] : pictures) {
            PoseWays ways = match_poses(a, b, kClear, 1, kOtherColour);
            made[{kPairs[at].second, kPairs[at].first}] = {ways.back, ways.there};
            made[{kPairs[at].first, kPairs[at].second}] = std::move(ways);
            ++at;
        }
        return made;
    });
}

void DonkeyKongThings::update(const DonkeyKong& dk, const DonkeyKong::SpriteList& list) {
    prepare(dk);
    const double now = double(dk.frame_count()) - 1.0;
    for (int i = 0; i < DonkeyKong::kSlots; ++i) {
        const uint8_t* s = &list[size_t(i) * 4];
        Track& a = tracks_[size_t(i)];
        const int code = s[0] && !(s[2] & 0x80) ? s[1] : 0;
        if (code == a.to) continue;
        const double frames = a.to ? frames_between(a.to, code) : 0.0;
        if (frames <= 0.0) {
            a = {code, code, now, 1.0};
            continue;
        }
        if (making_.valid()) ways_ = making_.get();
        // Hardly begun and already left: straight on from the one before.
        const double gone = a.from == a.to ? 1.0 : way(i, now);
        if (gone >= 0.5 || a.from == code || frames_between(a.from, code) <= 0.0) a = {a.to, code, now, frames};
        else a.to = code;
    }
}

bool DonkeyKongThings::draw(const DonkeyKong& dk, int i, const uint8_t* s, double t, int k, std::vector<uint32_t>& out) const {
    if (!between(i, t)) return false;
    const Track& a = tracks_[size_t(i)];
    const double u = way(i, t);
    const int size = 16 * k, colour = s[2] & 0x0F;
    const bool kicks = (a.to & 0x7F) == 0x14;
    const int from = kicks ? a.from : a.from & 0x7F, to = kicks ? a.to : a.to & 0x7F;
    const bool mirror = !kicks && (a.to & 0x80);
    if (is_wheel(to)) {
        // Its rim stays; on the red hub (8 x 6), the blue bar (6 x 2) turns a third of a half turn.
        constexpr double kX = 7.0, kY = 8.0, kFlat = 0.75;
        const PosePicture p = upright(dk, to, colour), level = upright(dk, 0x51, colour);
        const uint32_t bar = level.at(7, 7), hub = level.at(7, 5);
        const double step = (to - from + 3) % 3 == 1 ? 1.0 : -1.0; // 50 rising to the right, 51 level, 52 falling
        const double angle = kThirdOfHalfTurn * ((from - 0x51) + step * u), c = std::cos(angle), n = std::sin(angle);
        out.assign(size_t(size) * size_t(size), kClear);
        for (int y = 0; y < size; ++y)
            for (int x = 0; x < size; ++x) {
                uint32_t v = p.at(x / k, y / k);
                if (v == bar || v == hub) {
                    const double dx = (x + 0.5) / k - kX, dy = ((y + 0.5) / k - kY) / kFlat;
                    v = std::abs(dx * c + dy * n) < 3.0 && std::abs(dy * c - dx * n) < 1.2 ? bar : hub;
                }
                out[size_t(y) * size_t(size) + size_t(mirror ? size - 1 - x : x)] = v;
            }
        return true;
    }
    const auto it = ways_.find({from, to});
    if (it == ways_.end()) return false;
    blend_poses(upright(dk, from, colour), upright(dk, to, colour), it->second, u, kClear, k, out);
    if (mirror)
        for (int y = 0; y < size; ++y) std::reverse(out.begin() + y * size, out.begin() + (y + 1) * size);
    return true;
}

} // namespace ae
