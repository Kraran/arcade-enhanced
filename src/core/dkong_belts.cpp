#include "core/dkong_belts.h"

#include <algorithm>
#include <cmath>

namespace ae {

namespace {

constexpr int kSurface = 0xB1;                             // the belts' tile
constexpr std::array<int, 3> kLine = {11, 16, 26};         // of tiles
constexpr std::array<uint16_t, 3> kTimer = {0x62A0, 0x62A2, 0x62A5}; // one less each time the belt moves; its way next to it
constexpr int kHalf = 14;                                  // the middle belt's right half, from this column
constexpr double kPace = 2.0;                              // frames for a pixel
constexpr int kFirstWheel = 57, kLastWheel = 62;           // two for the top belt, the right and the left of the middle one, two for the bottom one

} // namespace

void DonkeyKongBelts::update(const DonkeyKong& dk) {
    const bool was = shown_ && dk.frame_count() == frame_ + 1;
    frame_ = dk.frame_count();
    shown_ = dk.peek(0x6227) == 2;
    for (const int line : kLine) shown_ = shown_ && dk.tile(2, line) == kSurface && dk.tile(25, line) == kSurface;
    if (!shown_) return;
    for (size_t b = 0; b < belts_.size(); ++b) {
        Belt& belt = belts_[b];
        const uint8_t timer = dk.peek(kTimer[b]);
        const int step = !was || timer == belt.timer ? 0 : dk.peek(uint16_t(kTimer[b] + 1)) & 0x80 ? -1 : 1;
        belt.timer = timer;
        if (!was) belt.at.fill(belt.at[0]);
        std::copy_backward(belt.at.begin(), belt.at.end() - 1, belt.at.end());
        belt.at[0] += step;
    }
}

// The mean of the last two frames: a steady half pixel a frame.
double DonkeyKongBelts::travel(int b, double t) const {
    const std::array<int, 4>& at = belts_[size_t(b)].at;
    const double age = std::clamp(double(frame_) - t, 0.0, 1.0), end = age + kPace;
    double sum = 0.0;
    for (int n = 0; n < int(at.size()); ++n) {
        const double part = std::min(end, n + 1.0) - std::max(age, double(n));
        if (part > 0.0) sum += part * (at[size_t(n)] - at[0]);
    }
    return at[0] + sum / kPace;
}

void DonkeyKongBelts::draw(const DonkeyKong& dk, double t, int k, std::vector<uint32_t>& out) const {
    if (!shown_) return;
    const int w = DonkeyKong::kScreenWidth * k, cell = 8 * k;
    std::vector<uint32_t> tile;
    for (int b = 0; b < 3; ++b) {
        const double gone = travel(b, t);
        const int top = kLine[size_t(b)] * cell;
        for (int cx = 0; cx < DonkeyKong::kScreenWidth / 8; ++cx) {
            if (dk.tile(cx, kLine[size_t(b)]) != kSurface) continue;
            const int shift = int(std::lround((b == 1 && cx < kHalf ? -gone : gone) * k));
            for (int y = top; y < top + cell; ++y) {
                uint32_t* row = &out[size_t(y) * size_t(w) + size_t(cx * cell)];
                tile.assign(row, row + cell);
                for (int x = 0; x < cell; ++x) row[x] = tile[size_t(((x - shift) % cell + cell) % cell)];
            }
        }
    }
}

bool DonkeyKongBelts::draw_wheel(const DonkeyKong& dk, int i, const uint8_t* s, double t, int k, std::vector<uint32_t>& out) const {
    const int code = s[1] & 0x7F;
    if (!shown_ || i < kFirstWheel || i > kLastWheel || code < 0x50 || code > 0x52) return false;
    // The rim stays; on the red hub (8 x 6), the blue bar (6 x 2) turns, clockwise when the belt goes to the right.
    constexpr double kX = 7.0, kY = 8.0, kFlat = 0.75, kRadius = 5.0;
    const uint8_t level[4] = {100, 0x51, uint8_t(s[2] & 0x0F), 100};
    std::array<uint32_t, 256> p;
    dk.sprite_upright(level, p.data(), kClear);
    const uint32_t bar = p[7 * 16 + 7], hub = p[5 * 16 + 7];
    const bool mirror = s[1] & 0x80;
    const double gone = travel((i - kFirstWheel) / 2, t);
    const double angle = (i == 60 ? -gone : gone) / kRadius * (mirror ? -1.0 : 1.0), c = std::cos(angle), n = std::sin(angle);
    const int size = 16 * k;
    out.resize(size_t(size) * size_t(size));
    for (int y = 0; y < size; ++y)
        for (int x = 0; x < size; ++x) {
            uint32_t v = p[size_t(y / k) * 16 + size_t(x / k)];
            if (v == bar || v == hub) {
                const double dx = (x + 0.5) / k - kX, dy = ((y + 0.5) / k - kY) / kFlat;
                v = std::abs(dx * c + dy * n) < 3.0 && std::abs(dy * c - dx * n) < 1.2 ? bar : hub;
            }
            out[size_t(y) * size_t(size) + size_t(mirror ? size - 1 - x : x)] = v;
        }
    return true;
}

} // namespace ae
