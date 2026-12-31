#include "core/frogger_home.h"

#include <cmath>

namespace ae {

namespace {

constexpr int kW = Frogger::kScreenWidth, kH = Frogger::kScreenHeight;
constexpr int kTile = 8;

// `much` out of 255.
uint32_t dimmed(uint32_t c, uint32_t much) {
    much += much >> 7;
    return ((c & 0xFF00FFu) * much >> 8 & 0xFF00FFu) | ((c & 0xFF00u) * much >> 8 & 0xFF00u);
}

} // namespace

uint32_t FroggerHome::outline(const Frogger& s, int bay) {
    uint32_t sum = 2166136261u;
    for (int y = 0; y < kRows * kTile; ++y)
        for (int c = 0; c < kColumns; ++c) {
            const uint16_t tile = s.shown_tile(kRow + y / kTile, column(bay) + c);
            uint32_t dots = 0;
            for (int x = 0; x < kTile; ++x) dots |= uint32_t(s.tile_dot(tile, x, y % kTile) != 0) << x;
            sum = (sum ^ dots) * 16777619u;
        }
    return sum;
}

uint8_t FroggerHome::filled(const Frogger& s) const { return uint8_t(drawn(s, drawing) | drawn(s, counted_drawing)); }

uint8_t FroggerHome::drawn(const Frogger& s, uint32_t what) const {
    if (s.row_shift(kRow) || s.row_shift(kRow + 1)) return 0;
    uint32_t bays = 0;
    for (int bay = 0; bay < Frogger::kBays; ++bay)
        if (outline(s, bay) == what) bays |= 1u << bay;
    return uint8_t(bays);
}

void FroggerHome::prepare(FrogKind kind, int k) {
    if (k == k_ && kind == kind_) return;
    kind_ = kind;
    k_ = k;
    if (!body_) body_ = std::make_unique<FrogBody>();
    for (int i = 0; i < kPictures; ++i) {
        const float breath = i < kBreaths ? float(i) - 1.0f : i == kCroak ? 2.6f : 0.0f, shut = i < kBreaths || i == kCroak ? 0.0f : i == kBreaths ? 0.5f : 1.0f;
        body_->draw_portrait(kind, breath, shut, kSide * k, pictures_[size_t(i)]);
    }
}

// Each at its own pace: a breath a second and a half, a blink every few seconds.
int FroggerHome::picture(int bay, double t) {
    const double blinks = 250.0 + 37.0 * bay, at = std::fmod(t + 91.0 * bay, blinks);
    if (at < 10.0) return at < 2.0 || at >= 8.0 ? kBreaths : kBreaths + 1;
    const double breath = std::sin((t + 23.0 * bay) * 6.2831853 / (84.0 + 5.0 * bay));
    return breath < -0.4 ? 0 : breath > 0.4 ? 2 : 1;
}

void FroggerHome::paint(uint8_t bays, double t, int k, std::vector<uint32_t>& out, uint8_t counted, uint32_t mark) const {
    if (k != k_) return;
    const int side = kSide * k, w = kW * k, ground = kTop * k;
    for (int bay = 0; bay < Frogger::kBays; ++bay) {
        if (!(bays >> bay & 1)) continue;
        const std::vector<uint32_t>& from = pictures_[size_t(counted >> bay & 1 ? (std::fmod(t, 16.0) < 8.0 ? kCroak : 1) : picture(bay, t))];
        const int hop = counted >> bay & 1 ? int(std::lround(2.5 * k * std::abs(std::sin(t * 3.14159265 / 16.0)))) : 0;
        const int x0 = int(std::lround(left(bay) * float(k)));
        // Its shadow, as the others' (FroggerMotion): a pixel to the right, two below.
        for (int pass = 0; pass < 2; ++pass)
            for (int y = 0; y < side; ++y) {
                const int line = ground + y + (pass ? -hop : 2 * k);
                if (line < 0 || line >= kH * k) continue;
                for (int x = 0; x < side; ++x) {
                    const uint32_t c = from[size_t(y) * size_t(side) + size_t(x)];
                    const int column = x0 + x + (pass ? 0 : k);
                    if (!c || column < 0 || column >= w) continue;
                    uint32_t& to = out[size_t(line) * size_t(w) + size_t(column)];
                    to = pass ? ((c & 0xFFFFFFu) + dimmed(to, 255 - (c >> 24))) | (c >> 31 ? mark : 0u) : dimmed(to, 255 - (c >> 24) * 9 / 16);
                }
            }
    }
}

} // namespace ae
