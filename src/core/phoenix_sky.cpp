#include "core/phoenix_sky.h"

#include <algorithm>
#include <cmath>

namespace ae {

namespace {

// Each game pixel's s source pixels to t (the parts of them it covers).
std::vector<std::vector<std::pair<int, float>>> area_weights(int s, int t) {
    std::vector<std::vector<std::pair<int, float>>> w;
    w.resize(size_t(t));
    for (int o = 0; o < t; ++o) {
        const double a = double(o) * s / t, b = double(o + 1) * s / t;
        for (int i = int(a); i < s && double(i) < b; ++i) {
            const double part = std::min(b, double(i + 1)) - std::max(a, double(i));
            if (part > 1e-9) w[size_t(o)].push_back({i, float(part / (b - a))});
        }
    }
    return w;
}

} // namespace

bool PhoenixSky::build(const uint32_t* src, int w, int h, int scale) {
    pixels_.clear();
    scale_ = length_ = 0;
    if (!src || w < kWidth || w % kWidth != 0) return false;
    int s = w / kWidth;
    const int length = h / s;
    if (length < kLoopFrom + kSeam + kLines) return false;
    // Whole game lines: the lines left over at the top are dropped.
    int top = h - length * s;
    std::vector<uint32_t> resized;
    if (scale > 0 && scale != s) {
        // Each game pixel's s x s pixels averaged to scale x scale.
        const auto wt = area_weights(s, scale);
        const int W2 = kWidth * scale;
        resized.resize(size_t(W2) * size_t(length) * size_t(scale));
        std::vector<float> acc(size_t(W2) * 4);
        for (int g = 0; g < length; ++g)
            for (int oy = 0; oy < scale; ++oy) {
                std::fill(acc.begin(), acc.end(), 0.0f);
                for (const auto& [iy, fy] : wt[size_t(oy)]) {
                    const uint32_t* row = src + size_t(top + g * s + iy) * size_t(w);
                    for (int gx = 0; gx < kWidth; ++gx)
                        for (int ox = 0; ox < scale; ++ox) {
                            float* a = &acc[size_t(gx * scale + ox) * 4];
                            for (const auto& [ix, fx] : wt[size_t(ox)]) {
                                const uint32_t p = row[gx * s + ix];
                                const float k = fx * fy;
                                a[0] += float(p & 255) * k;
                                a[1] += float((p >> 8) & 255) * k;
                                a[2] += float((p >> 16) & 255) * k;
                                a[3] += float(p >> 24) * k;
                            }
                        }
                }
                uint32_t* d = &resized[(size_t(g) * size_t(scale) + size_t(oy)) * size_t(W2)];
                for (int x = 0; x < W2; ++x) {
                    const float* a = &acc[size_t(x) * 4];
                    auto c = [](float v) { return uint32_t(std::clamp(int(v + 0.5f), 0, 255)); };
                    d[x] = c(a[0]) | c(a[1]) << 8 | c(a[2]) << 16 | c(a[3]) << 24;
                }
            }
        src = resized.data();
        w = W2;
        s = scale;
        top = 0;
    }
    const size_t W = size_t(w);
    pixels_.resize(size_t(length + kPreroll) * size_t(s) * W);
    for (int r = 0; r < length * s; ++r)
        std::copy_n(src + size_t(top + r) * W, W, pixels_.begin() + ptrdiff_t(size_t(r) * W));
    // The loop: the top kSeam lines fade into those above line kLoopFrom
    // (which follow them once the strip has gone round).
    const int seam = kSeam * s, back = (length - kLoopFrom) * s;
    for (int r = 0; r < seam; ++r) {
        const int k = int(256.0f * (1.0f - float(r) / float(seam)) + 0.5f); // the part of the lines it loops to
        uint32_t* d = &pixels_[size_t(r) * W];
        const uint32_t* o = src + size_t(top + r + back) * W;
        for (size_t x = 0; x < W; ++x) {
            const uint32_t a = d[x], b = o[x];
            uint32_t v = 0;
            for (int sh = 0; sh < 32; sh += 8) {
                const int ca = int((a >> sh) & 255), cb = int((b >> sh) & 255);
                v |= uint32_t(ca + (((cb - ca) * k) >> 8)) << sh;
            }
            d[x] = v;
        }
    }
    // Under the first line: the picture mirrored.
    const size_t base = size_t(length) * size_t(s);
    for (size_t j = 0; j < size_t(kPreroll) * size_t(s); ++j)
        std::copy_n(pixels_.begin() + ptrdiff_t((base - 1 - j) * W), W, pixels_.begin() + ptrdiff_t((base + j) * W));
    scale_ = s;
    length_ = length;
    return true;
}

std::vector<PhoenixSky::Span> PhoenixSky::spans(double rows, int length) {
    std::vector<Span> out;
    if (length < kLoopFrom + kSeam + kLines) return out;
    const double L = double(length), loop = L - double(kLoopFrom);
    rows = std::max(0.0, rows);
    // Unfolded strip line at the top of what is left to draw (the screen's
    // line y shows the strip from kMiddle + rows - y down).
    double uz = double(kMiddle) + rows, y = 0.0;
    while (y < double(kLines) - 1e-9 && out.size() < 8) {
        double low = uz - (double(kLines) - y);
        double brk = -1e18; // the last loop point under uz
        if (uz > L) {
            brk = L + std::floor((uz - L) / loop) * loop;
            if (brk >= uz) brk -= loop;
        }
        low = std::max({low, brk, -double(kPreroll)});
        if (uz - low <= 1e-9) break;
        // Folded into the picture: past its end, back to kLoopFrom.
        const double fz = uz > L ? double(kLoopFrom) + (uz - brk) : uz;
        out.push_back({L - fz, uz - low, y});
        y += uz - low;
        uz = low;
    }
    return out;
}

} // namespace ae
