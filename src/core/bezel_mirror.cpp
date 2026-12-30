#include "core/bezel_mirror.h"

#include <algorithm>
#include <cmath>

namespace ae {

namespace {

constexpr int kDeep = BezelMirror::kDeep, kFar = BezelMirror::kReach + 9; // game pixels from the edge that count
constexpr float kMirror = 2.7f, kHalo = 0.24f;
constexpr int kMaxTaps = 24;

// How each step towards the rim sees the picture, across the edge and along it.
struct Lens {
    float sharp[kDeep + 1][kFar], soft[kDeep + 1][kFar];
    float sharp_along[kDeep + 1][kMaxTaps + 1], soft_along[kDeep + 1][kMaxTaps + 1];
    std::array<float, 256> light;
    Lens() {
        for (int j = 0; j <= kDeep; ++j) {
            const float u = float(j) / float(kDeep), at = u * float(BezelMirror::kReach);
            const float blur = 1.0f + 0.11f * at, left = kMirror * (1.0f - 0.80f * u) * (1.0f - 0.80f * u);
            float all = 0.0f;
            for (int d = 0; d < kFar; ++d) {
                const float off = (float(d) + 0.5f - at) / blur;
                sharp[j][d] = std::exp(-0.5f * off * off);
                all += sharp[j][d];
                soft[j][d] = kHalo * std::exp(-(float(d) + 0.6f * at) / 7.0f);
            }
            for (int d = 0; d < kFar; ++d) sharp[j][d] *= left / std::max(all, 1.5f);
            spread(sharp_along[j], blur);
            spread(soft_along[j], 5.0f + 0.12f * at);
        }
        for (int v = 0; v < 256; ++v) { // what is dark shines on nothing
            const float x = float(v) / 255.0f, on = std::clamp((x - 0.10f) / 0.35f, 0.0f, 1.0f);
            light[size_t(v)] = std::pow(x, 2.2f) * on;
        }
    }
    static void spread(float* taps, float sigma) {
        float all = 0.0f;
        for (int n = 0; n <= kMaxTaps; ++n) {
            taps[n] = std::exp(-0.5f * float(n * n) / (sigma * sigma));
            all += n ? 2.0f * taps[n] : taps[n];
        }
        for (int n = 0; n <= kMaxTaps; ++n) taps[n] = taps[n] / all < 0.0005f ? 0.0f : taps[n] / all;
    }
};

const Lens& lens() {
    static const Lens l;
    return l;
}

} // namespace

void BezelMirror::update(const uint32_t* pixels, int w, int h, int k, const std::vector<Flame>& flames) {
    const Lens& l = lens();
    const int hop = std::max(1, k / 2); // two by two dots of each game pixel are enough
    const int seen = (k + hop - 1) / hop;
    const float share = 1.0f / float(seen * seen);
    for (int s = 0; s < kSides; ++s) {
        const bool upright = s == Left || s == Right;
        const int length = upright ? h : w, far = std::min(kFar, upright ? w : h);
        Wall& wall = walls_[size_t(s)];
        wall.knots = length / kStep + 1;
        wall.light.assign(size_t(wall.knots * (kDeep + 1)), Rgb{});
        wall.most = 0.0f;
        sharp_.assign(size_t(length * (kDeep + 1)), Rgb{});
        soft_.assign(size_t(length * (kDeep + 1)), Rgb{});
        bool any = false;
        close_.clear();
        for (const Flame& f : flames)
            if ((s == Left ? f.x : s == Right ? float(w) - f.x : s == Top ? f.y : float(h) - f.y) < float(far) + 3.0f * f.size) close_.push_back(f);
        for (int i = 0; i < length; ++i)
            for (int d = 0; d < far; ++d) {
                const int x = s == Left ? d : s == Right ? w - 1 - d : i, y = s == Top ? d : s == Bottom ? h - 1 - d : i;
                Rgb c{};
                for (int v = 0; v < k; v += hop)
                    for (int u = 0; u < k; u += hop) {
                        const uint32_t p = pixels[size_t(y * k + v) * size_t(w * k) + size_t(x * k + u)];
                        if (!(p & 0xE0E0E0u)) continue;
                        c[0] += l.light[(p >> 16) & 255];
                        c[1] += l.light[(p >> 8) & 255];
                        c[2] += l.light[p & 255];
                    }
                if (c[0] + c[1] + c[2] > 0.0f) {
                    // To the eye: the ground, plain blue or red, is dim beside a flame.
                    const float bright = share * (0.12f + 0.88f * (0.21f * c[0] + 0.72f * c[1] + 0.07f * c[2]) / std::max({c[0], c[1], c[2]}));
                    for (float& v : c) v *= bright;
                }
                for (const Flame& f : close_) {
                    const float dx = (float(x) + 0.5f - f.x) / f.size, dy = (float(y) + 0.5f - f.y) / f.size, off = dx * dx + dy * dy;
                    if (off > 9.0f) continue;
                    const float much = std::exp(-0.5f * off);
                    for (size_t n = 0; n < 3; ++n) c[n] += much * f.light[n];
                }
                if (c[0] + c[1] + c[2] <= 0.0f) continue;
                any = true;
                for (int j = 0; j <= kDeep; ++j) {
                    const size_t to = size_t(j * length + i);
                    for (size_t n = 0; n < 3; ++n) {
                        sharp_[to][n] += l.sharp[j][d] * c[n];
                        soft_[to][n] += l.soft[j][d] * c[n];
                    }
                }
            }
        if (!any) continue;
        for (int j = 0; j <= kDeep; ++j)
            for (int i = 0; i < wall.knots; ++i) {
                Rgb sum{};
                const auto gather = [&](const std::vector<Rgb>& from, const float* taps) {
                    for (int n = -kMaxTaps; n <= kMaxTaps; ++n) {
                        const float much = taps[std::abs(n)];
                        const int at = i * kStep + n;
                        if (much == 0.0f || at < 0 || at >= length) continue;
                        const Rgb& c = from[size_t(j * length + at)];
                        for (size_t m = 0; m < 3; ++m) sum[m] += much * c[m];
                    }
                };
                gather(sharp_, l.sharp_along[j]);
                gather(soft_, l.soft_along[j]);
                // A dull wall keeps the colour more than the white.
                const float pale = 0.45f * std::min({sum[0], sum[1], sum[2]});
                Rgb& out = wall.light[size_t(i * (kDeep + 1) + j)];
                for (size_t m = 0; m < 3; ++m) {
                    out[m] = std::pow(1.0f - std::exp(pale - sum[m]), 1.0f / 2.2f);
                    if (out[m] < 0.02f) out[m] = 0.0f;
                    wall.most = std::max(wall.most, out[m]);
                }
            }
    }
}

} // namespace ae
