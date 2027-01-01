#include "core/defender_poses.h"

#include <algorithm>
#include <cmath>

namespace ae {

namespace {

constexpr uint32_t kOpaque = 0xFF000000u;

bool human(int p) { return p == 0xF901 || p == 0xF90B || p == 0xF915 || p == 0xF91F; }
bool bomber(int p) { return p >= 0xF929 && p <= 0xF947; }
bool lander(int p) { return p == 0xF985 || p == 0xF98F || p == 0xF999; }
bool baiter(int p) { return p == 0xF9A3 || p == 0xF9AD || p == 0xF9B7; }

PosePicture framed(const Defender& d, uint16_t description) {
    const Defender::Picture from = d.picture(description);
    constexpr int kMargin = DefenderPoses::kMargin;
    PosePicture p{from.w + 2 * kMargin, from.h + 2 * kMargin, {}, {}};
    p.px.assign(size_t(p.w) * size_t(p.h), 0);
    for (int y = 0; y < from.h; ++y)
        for (int x = 0; x < from.w; ++x)
            if (const uint8_t v = from.v[size_t(y * from.w + x)]) p.at(x + kMargin, y + kMargin) = kOpaque | v;
    return p;
}

} // namespace

int DefenderPoses::length(uint16_t from, uint16_t to, int held) {
    if (from == to) return 0;
    if ((lander(from) && lander(to)) || (baiter(from) && baiter(to)) || (bomber(from) && bomber(to))) return std::clamp(held, 2, 8);
    if (human(from) && human(to)) return std::clamp(held, 4, 16);
    return 0;
}

void DefenderPoses::clear() {
    ways_.clear();
    kept_.clear();
}

// Those whose way the shapes do not tell: the lights and the windows of what
// goes round, a leg that steps out. What blinks fades.
bool DefenderPoses::drawn(const Defender& d, uint16_t from, uint16_t to, double u, int k, Cel& cel) {
    constexpr int kOne = 0xF98F - 0xF985; // from a description to the next
    const bool land = lander(from) && lander(to), bait = baiter(from) && baiter(to);
    const bool right = from >= 0xF915, step = human(from) && human(to) && right == (to >= 0xF915);
    if (!land && !bait && !step) return false;
    const Defender::Picture a = d.picture(from), b = d.picture(to);
    if (a.w != b.w || a.h != b.h || a.v.empty()) return false;
    // How far round, in pixels: 3 from a window to the next.
    double round = 0.0;
    if (!step) {
        const int first = land ? 0xF985 : 0xF9A3, one = (from - first) / kOne, other = (to - first) / kOne;
        round = one + ((other - one + 3) % 3 == 1 ? u : -u);
    }
    const auto comb = [](double x, double start) { // each third pixel
        const double at = std::fmod(x - start + 30.0, 3.0);
        return at < 1.0;
    };
    cel.w = (a.w + 2 * kMargin) * k;
    cel.h = (a.h + 2 * kMargin) * k;
    cel.v.assign(size_t(cel.w) * size_t(cel.h), 0);
    for (int j = 0; j < a.h * k; ++j)
        for (int i = 0; i < a.w * k; ++i) {
            const int x = i / k, y = j / k;
            const double at = (i + 0.5) / k;
            const uint8_t was = a.v[size_t(y * a.w + x)], is = b.v[size_t(y * a.w + x)];
            uint16_t v = was;
            if (land && (y == 2 || y == 3) && x >= 1 && x < 8) {
                v = at >= 2.0 && at < 7.0 && comb(at, 3.0 - round) ? 0 : 3;
            } else if (bait && y == 1 && x >= 2 && x < 9) { // the far side goes the other way
                v = comb(at, 2.0 - round) ? 7 : 0;
            } else if (bait && y == 2 && x >= 1 && x < 10) {
                v = comb(at, 3.0 + round) ? 0 : 4;
            } else if (was != is) {
                if (step) { // from the leg that stays
                    const double out = was ? 1.0 - u : u, away = right ? at - x : x + 1.0 - at;
                    v = away < out ? was | is : 0;
                } else {
                    v = mix(was, is, int(std::lround(u * 16.0)));
                }
            }
            cel.v[size_t((j + kMargin * k) * cel.w + i + kMargin * k)] = v;
        }
    return true;
}

const DefenderPoses::Cel& DefenderPoses::between(const Defender& d, uint16_t from, uint16_t to, double u, int k) {
    if (k_ != k) {
        kept_.clear();
        k_ = k;
    }
    const int step = int(std::lround(std::clamp(u, 0.0, 1.0) * kSteps));
    Cel& cel = kept_[{from, to, step}];
    if (!cel.v.empty()) return cel;
    if (drawn(d, from, to, double(step) / kSteps, k, cel)) return cel;
    const PosePicture a = framed(d, from), b = framed(d, to);
    auto known = ways_.find({from, to});
    if (known == ways_.end()) known = ways_.emplace(std::pair{from, to}, match_poses(a, b, 0, 1, 12.0)).first;
    std::vector<uint32_t> out;
    blend_poses(a, b, known->second, double(step) / kSteps, 0, k, out, 0.0); // colours do not mix: they are numbers
    cel.w = a.w * k;
    cel.h = a.h * k;
    cel.v.resize(out.size());
    std::transform(out.begin(), out.end(), cel.v.begin(), [](uint32_t c) { return uint16_t(c & 15); });
    return cel;
}

void DefenderPoses::turned(const std::vector<uint8_t>& v, int w, int h, double axis, double side, int k, Cel& out) {
    out.w = w * k;
    out.h = h * k;
    out.v.assign(size_t(out.w) * size_t(out.h), 0);
    side = std::max(side, 0.05);
    for (int x = 0; x < out.w; ++x) {
        const int from = int(std::floor(((x + 0.5) / k - axis) / side + axis));
        if (from < 0 || from >= w) continue;
        for (int y = 0; y < out.h; ++y) out.v[size_t(y * out.w + x)] = v[size_t(y / k * w + from)];
    }
}

} // namespace ae
