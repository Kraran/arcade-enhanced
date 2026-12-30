#include "core/bezel_mirror.h"

#include "core/parallel.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <thread>

namespace ae {

namespace {

constexpr int kDeep = BezelMirror::kDeep, kFar = BezelMirror::kReach + 9; // game pixels from the edge that count
constexpr float kMirror = 2.7f, kHalo = 0.24f;
constexpr int kMaxTaps = 24, kSteps = 16; // steps to the rim, and up to a round number: worked out together

// How each step towards the rim sees the picture, across the edge and along it.
struct Lens {
    float sharp[kFar][kSteps]{}, soft[kFar][kSteps]{};
    float sharp_along[kDeep + 1][kMaxTaps + 1], soft_along[kDeep + 1][kMaxTaps + 1];
    std::array<float, 256> light;
    // As shown on a screen: by the square root of the light, up to 3.
    static constexpr int kTones = 768;
    std::array<float, kTones + 2> tone;
    float shown(float much) const {
        const float at = std::sqrt(std::clamp(much, 0.0f, 8.99f)) * float(kTones) / 3.0f;
        const int i = int(at);
        return tone[size_t(i)] + (tone[size_t(i) + 1] - tone[size_t(i)]) * (at - float(i));
    }
    Lens() {
        for (int j = 0; j <= kDeep; ++j) {
            const float u = float(j) / float(kDeep), at = u * float(BezelMirror::kReach);
            const float blur = 1.0f + 0.11f * at, left = kMirror * (1.0f - 0.80f * u) * (1.0f - 0.80f * u);
            float all = 0.0f;
            for (int d = 0; d < kFar; ++d) {
                const float off = (float(d) + 0.5f - at) / blur;
                sharp[d][j] = std::exp(-0.5f * off * off);
                all += sharp[d][j];
                soft[d][j] = kHalo * std::exp(-(float(d) + 0.6f * at) / 7.0f);
            }
            for (int d = 0; d < kFar; ++d) sharp[d][j] *= left / std::max(all, 1.5f);
            spread(sharp_along[j], blur);
            spread(soft_along[j], 5.0f + 0.12f * at);
        }
        for (size_t i = 0; i < tone.size(); ++i) {
            const float root = 3.0f * float(i) / float(kTones);
            tone[i] = std::pow(1.0f - std::exp(-root * root), 1.0f / 2.2f);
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

void BezelMirror::update(const uint32_t* pixels, int w, int h, int k, const std::vector<Flame>& flames, float ground) {
    lens(); // made here, not by several at once
    // The four walls at the same time.
    static ParallelFor workers(std::clamp(int(std::thread::hardware_concurrency()) - 1, 0, 3));
    workers.run(kSides, [&](int s) { reflect(Side(s), pixels, w, h, k, flames, ground); });
}

void BezelMirror::reflect(Side s, const uint32_t* pixels, int w, int h, int k, const std::vector<Flame>& flames, float ground) {
    const Lens& l = lens();
    const int hop = std::max(1, k / 2); // two by two dots of each game pixel are enough
    const int seen = (k + hop - 1) / hop;
    const float share = 1.0f / float(seen * seen);
    const bool upright = s == Left || s == Right;
    const int length = upright ? h : w, far = std::min(kFar, upright ? w : h);
    Wall& wall = walls_[size_t(s)];
    wall.knots = length / kStep + 1;
    wall.light.assign(size_t(wall.knots * (kDeep + 1)), Rgb{});
    wall.most = 0.0f;
    wall.sharp.assign(size_t(length * (kDeep + 1)), Rgb{});
    wall.soft.assign(size_t(length * (kDeep + 1)), Rgb{});
    bool any = false;
    wall.close.clear();
    for (const Flame& f : flames)
        if ((s == Left ? f.x : s == Right ? float(w) - f.x : s == Top ? f.y : float(h) - f.y) < float(far) + 3.0f * f.size) wall.close.push_back(f);
    wall.seen.assign(size_t(length * far), Rgb{});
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
            if (c[0] + c[1] + c[2] <= 0.0f) continue;
            // To the eye: the ground, plain blue or red, is dim beside a flame.
            const float bright = share * (0.12f + 0.88f * (0.21f * c[0] + 0.72f * c[1] + 0.07f * c[2]) / std::max({c[0], c[1], c[2]}));
            for (size_t n = 0; n < 3; ++n) wall.seen[size_t(i * far + d)][n] = bright * c[n];
        }
    // A sky or a landscape that shines all along the edge: a part of it is left.
    Rgb common{};
    if (ground > 0.0f)
        for (size_t n = 0; n < 3; ++n) {
            wall.level.clear(); // one in five is enough
            for (size_t m = 0; m < wall.seen.size(); m += 5) wall.level.push_back(wall.seen[m][n]);
            const auto middle = wall.level.begin() + std::ptrdiff_t(wall.level.size() / 2);
            std::nth_element(wall.level.begin(), middle, wall.level.end());
            common[n] = ground * *middle;
        }
    for (int i = 0; i < length; ++i) {
        float sharp[3][kSteps]{}, soft[3][kSteps]{};
        bool lit = false;
        for (int d = 0; d < far; ++d) {
            const int x = s == Left ? d : s == Right ? w - 1 - d : i, y = s == Top ? d : s == Bottom ? h - 1 - d : i;
            Rgb c = wall.seen[size_t(i * far + d)];
            for (size_t n = 0; n < 3; ++n) c[n] = std::max(0.0f, c[n] - common[n]);
            for (const Flame& f : wall.close) {
                const float dx = (float(x) + 0.5f - f.x) / f.size, dy = (float(y) + 0.5f - f.y) / f.size, off = dx * dx + dy * dy;
                if (off > 9.0f) continue;
                const float much = std::exp(-0.5f * off);
                for (size_t n = 0; n < 3; ++n) c[n] += much * f.light[n];
            }
            if (c[0] + c[1] + c[2] <= 0.0f) continue;
            lit = true;
            for (size_t n = 0; n < 3; ++n)
                for (int j = 0; j < kSteps; ++j) {
                    sharp[n][j] += l.sharp[d][j] * c[n];
                    soft[n][j] += l.soft[d][j] * c[n];
                }
        }
        if (!lit) continue;
        any = true;
        for (int j = 0; j <= kDeep; ++j)
            for (size_t n = 0; n < 3; ++n) {
                wall.sharp[size_t(j * length + i)][n] = sharp[n][j];
                wall.soft[size_t(j * length + i)][n] = soft[n][j];
            }
    }
    if (!any) return;
    for (int j = 0; j <= kDeep; ++j)
        for (int i = 0; i < wall.knots; ++i) {
            Rgb sum{};
            const auto blend = [&](const std::vector<Rgb>& from, const float* taps) {
                int reach = kMaxTaps;
                while (reach > 0 && taps[reach] == 0.0f) --reach;
                const int middle = i * kStep;
                for (int n = std::max(-reach, -middle); n <= reach && middle + n < length; ++n) {
                    const float much = taps[std::abs(n)];
                    const int at = middle + n;
                    const Rgb& c = from[size_t(j * length + at)];
                    for (size_t m = 0; m < 3; ++m) sum[m] += much * c[m];
                }
            };
            blend(wall.sharp, l.sharp_along[j]);
            blend(wall.soft, l.soft_along[j]);
            // A dull wall keeps the colour more than the white.
            const float pale = 0.45f * std::min({sum[0], sum[1], sum[2]});
            Rgb& out = wall.light[size_t(i * (kDeep + 1) + j)];
            for (size_t m = 0; m < 3; ++m) {
                out[m] = l.shown(sum[m] - pale);
                if (out[m] < 0.02f) out[m] = 0.0f;
                wall.most = std::max(wall.most, out[m]);
            }
        }
}

void BezelMirror::gather(const uint32_t* from, int from_w, int from_h, int w, int h, std::vector<uint32_t>& out) {
    const int across = 2 * w, down = 2 * h, edge = 2 * kFar;
    out.assign(size_t(across) * size_t(down), 0);
    for (int y = 0; y < down; ++y) {
        const bool all = y < edge || y >= down - edge;
        const int y0 = y * from_h / down, y1 = std::max(y0 + 1, (y + 1) * from_h / down);
        for (int x = 0; x < across; ++x) {
            if (!all && x == edge && across > 2 * edge) x = across - edge; // the middle lights no wall
            const int x0 = x * from_w / across, x1 = std::max(x0 + 1, (x + 1) * from_w / across);
            uint32_t r = 0, g = 0, b = 0;
            for (int v = y0; v < y1; ++v)
                for (int u = x0; u < x1; ++u) {
                    const uint32_t p = from[size_t(v) * size_t(from_w) + size_t(u)];
                    r = std::max(r, p & 0xFF0000u);
                    g = std::max(g, p & 0xFF00u);
                    b = std::max(b, p & 0xFFu);
                }
            out[size_t(y) * size_t(across) + size_t(x)] = r | g | b;
        }
    }
}

} // namespace ae
