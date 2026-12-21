#include "core/phoenix_sky.h"

#include <algorithm>
#include <cmath>

namespace ae {

bool PhoenixSky::build(const uint32_t* src, int w, int h) {
    pixels_.clear();
    scale_ = length_ = 0;
    if (!src || w < kWidth || w % kWidth != 0) return false;
    const int s = w / kWidth;
    const int length = h / s;
    if (length < kLoopFrom + kSeam + kLines) return false;
    // Whole game lines: the lines left over at the top are dropped.
    const int top = h - length * s;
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
