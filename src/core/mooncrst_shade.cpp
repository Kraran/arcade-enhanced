#include "core/mooncrst_shade.h"

#include <algorithm>
#include <cmath>

namespace ae {

namespace {

// All in the bezel's pixels, from the opening's corner.
constexpr float kLeft = 34.0f, kTop = 30.6f; // how far the shadow reaches
constexpr float kPast = 3.0f;                // right and bottom: the lit part goes under the frame
constexpr float kRadius = 20.0f;             // the shadow's corner
constexpr float kSoft = 3.0f;                // its edge
constexpr float kInShadow = 0.24f;           // the light left in it

// How far inside the lit part a point is (negative: in the shadow).
float inside(float x, float y) {
    const float cx = (kLeft + ScreenShade::kWidth + kPast) / 2, cy = (kTop + ScreenShade::kHeight + kPast) / 2;
    const float qx = std::fabs(x - cx) - (ScreenShade::kWidth + kPast - kLeft) / 2 + kRadius;
    const float qy = std::fabs(y - cy) - (ScreenShade::kHeight + kPast - kTop) / 2 + kRadius;
    return kRadius - std::hypot(std::max(qx, 0.0f), std::max(qy, 0.0f)) - std::min(std::max(qx, qy), 0.0f);
}

// 0..1, the same for a pixel every time: the dark steps do not show as bands.
float grain(uint32_t x, uint32_t y) {
    uint32_t v = x * 0x9E3779B1u ^ y * 0x85EBCA77u;
    v = (v ^ (v >> 15)) * 0x2C1B3C6Du;
    v ^= v >> 13;
    return float(v & 0xFFFFu) / 65536.0f;
}

} // namespace

std::vector<uint32_t> ScreenShade::render(int w, int h) {
    std::vector<uint32_t> out;
    if (w <= 0 || h <= 0) return out;
    out.resize(size_t(w) * size_t(h));
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const float px = (float(x) + 0.5f) * kWidth / float(w), py = (float(y) + 0.5f) * kHeight / float(h);
            // The glass is a little brighter around its middle.
            const float u = (px - 274.0f) / 300.0f, v = (py - 239.0f) / 330.0f;
            const float glass = std::clamp(1.08f - 0.42f * (u * u + v * v), 0.0f, 1.0f);
            const float lit = 0.5f + 0.5f * std::erf(inside(px, py) / (kSoft * 1.41421356f));
            const float light = glass * (kInShadow + (1.0f - kInShadow) * lit), g = grain(uint32_t(x), uint32_t(y));
            auto level = [&](int c) { return uint32_t(float(c) * light + g); };
            out[size_t(y) * size_t(w) + size_t(x)] = 0xFF000000u | level(kRed) << 16 | level(kGreen) << 8 | level(kBlue);
        }
    return out;
}

} // namespace ae
