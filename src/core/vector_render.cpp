// Vector monitor renderer. See vector_render.h.
#include "core/vector_render.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>

namespace ae {

namespace {

// Linear light to a pixel byte: a soft shoulder rather than a hard clip, so
// that lines crossing, or a dot, glow brighter without going flat. A table
// of 1/256 steps up to 8.
constexpr int kToneSteps = 2048;
constexpr float kToneScale = 256.0f;
const std::array<uint8_t, kToneSteps + 1>& tone_table() {
    static const auto t = [] {
        std::array<uint8_t, kToneSteps + 1> a{};
        for (int i = 0; i <= kToneSteps; ++i) {
            const float v = float(i) / kToneScale;
            a[size_t(i)] = uint8_t(std::lround(std::min(1.0f, 1.0f - std::exp(-2.3f * v)) * 255.0f));
        }
        return a;
    }();
    return t;
}
inline uint32_t tone(float v) {
    const int i = int(v * kToneScale + 0.5f);
    return tone_table()[size_t(std::clamp(i, 0, kToneSteps))];
}

// One pass of a box blur of radius `r` along rows or columns, `ch` channels.
void box_blur(const std::vector<float>& in, std::vector<float>& out, int w, int h, int ch, int r, bool vertical) {
    out.assign(in.size(), 0.0f);
    const int n = vertical ? h : w, lines = vertical ? w : h;
    const float k = 1.0f / float(2 * r + 1);
    for (int l = 0; l < lines; ++l) {
        auto at = [&](int i) { return size_t(vertical ? (i * w + l) : (l * w + i)) * size_t(ch); };
        for (int c = 0; c < ch; ++c) {
            float sum = 0.0f;
            for (int i = -r; i <= r; ++i) sum += in[at(std::clamp(i, 0, n - 1)) + size_t(c)];
            for (int i = 0; i < n; ++i) {
                out[at(i) + size_t(c)] = sum * k;
                sum += in[at(std::min(i + r + 1, n - 1)) + size_t(c)] - in[at(std::max(i - r, 0)) + size_t(c)];
            }
        }
    }
}

} // namespace

void VectorRenderer::line(float x0, float y0, float x1, float y1, const float* rgb, float hw) {
    const float reach = hw + 1.0f;
    const int ax = std::max(0, int(std::floor(std::min(x0, x1) - reach)));
    const int bx = std::min(w_ - 1, int(std::ceil(std::max(x0, x1) + reach)));
    const int ay = std::max(0, int(std::floor(std::min(y0, y1) - reach)));
    const int by = std::min(h_ - 1, int(std::ceil(std::max(y0, y1) + reach)));
    if (ax > bx || ay > by) return;
    const float dx = x1 - x0, dy = y1 - y0;
    const float len2 = dx * dx + dy * dy;
    const float inv = len2 > 1e-6f ? 1.0f / len2 : 0.0f;
    const float len = std::sqrt(len2);
    for (int py = ay; py <= by; ++py) {
        dirty_[size_t(py)] = 1;
        const float cy = float(py) + 0.5f;
        // The span of this row the line can reach: a long line crosses a
        // row over a few pixels only.
        int sx0 = ax, sx1 = bx;
        if (std::fabs(dy) > 1e-3f) {
            const float xa = x0 + (cy - reach - y0) * dx / dy, xb = x0 + (cy + reach - y0) * dx / dy;
            const float pad = reach * len / std::fabs(dy);
            sx0 = std::max(ax, int(std::floor(std::min(xa, xb) - pad)));
            sx1 = std::min(bx, int(std::ceil(std::max(xa, xb) + pad)));
        }
        float* row = &acc_[size_t(py) * size_t(w_) * size_t(ch_)];
        for (int px = sx0; px <= sx1; ++px) {
            const float cx = float(px) + 0.5f;
            const float t = std::clamp(((cx - x0) * dx + (cy - y0) * dy) * inv, 0.0f, 1.0f);
            const float ex = x0 + t * dx - cx, ey = y0 + t * dy - cy;
            const float d2 = ex * ex + ey * ey;
            const float lim = hw + 0.5f;
            if (d2 >= lim * lim) continue;
            const float cov = std::min(1.0f, lim - std::sqrt(d2));
            float* p = row + size_t(px) * size_t(ch_);
            for (int c = 0; c < ch_; ++c) p[c] += rgb[c] * cov;
        }
    }
}

void VectorRenderer::render(const VectorList& lines, float pic_w, float pic_h, uint32_t* out, int w, int h,
                            const Style& style) {
    if (w <= 0 || h <= 0) return;
    // One channel when every line has the same colour (Asteroids: white),
    // the colour applied at the end.
    const uint32_t first = lines.empty() ? 0xFFFFFF : lines.front().rgb;
    bool mono = true;
    for (const VectorLine& l : lines)
        if (l.rgb != first) {
            mono = false;
            break;
        }
    const int ch = mono ? 1 : 3;
    const size_t n = size_t(w) * size_t(h) * size_t(ch);
    if (w != w_ || h != h_ || ch != ch_ || acc_.size() != n) {
        w_ = w;
        h_ = h;
        ch_ = ch;
        acc_.assign(n, 0.0f);
        dirty_.assign(size_t(h), 0);
    } else {
        // Clear only the rows drawn last time.
        const size_t row = size_t(w) * size_t(ch);
        for (int y = 0; y < h; ++y)
            if (dirty_[size_t(y)]) {
                std::memset(&acc_[size_t(y) * row], 0, row * sizeof(float));
                dirty_[size_t(y)] = 0;
            }
    }

    const float sx = float(w) / pic_w, sy = float(h) / pic_h;
    // About a pixel and a half at 1080 lines: the beam's width on the tube.
    const float hw = style.width > 0.0f ? style.width * 0.5f : std::max(0.55f, float(h) / 1000.0f * 0.8f);
    const float tint[3] = {float(style.tint >> 16 & 0xFF) / 255.0f, float(style.tint >> 8 & 0xFF) / 255.0f,
                           float(style.tint & 0xFF) / 255.0f};
    for (const VectorLine& l : lines) {
        float k = l.intensity * style.gain;
        if (k <= 0.0f) continue;
        const bool dot = std::fabs(l.x1 - l.x0) < 0.5f && std::fabs(l.y1 - l.y0) < 0.5f;
        if (dot) k *= style.dot_gain;
        float c[3];
        if (mono) {
            c[0] = k;
        } else {
            c[0] = float(l.rgb >> 16 & 0xFF) / 255.0f * k;
            c[1] = float(l.rgb >> 8 & 0xFF) / 255.0f * k;
            c[2] = float(l.rgb & 0xFF) / 255.0f * k;
        }
        line(l.x0 * sx, l.y0 * sy, l.x1 * sx, l.y1 * sy, c, dot ? hw * 1.25f : hw);
    }
    // The colour of a one-channel picture.
    float mono_rgb[3] = {1.0f, 1.0f, 1.0f};
    if (mono) {
        mono_rgb[0] = float(first >> 16 & 0xFF) / 255.0f;
        mono_rgb[1] = float(first >> 8 & 0xFF) / 255.0f;
        mono_rgb[2] = float(first & 0xFF) / 255.0f;
    }
    float mul[3];
    for (int c = 0; c < 3; ++c) mul[c] = mono_rgb[c] * tint[c];

    // The glow: the picture at a quarter of its size, blurred, added back.
    const int f = 4;
    const int gw = std::max(1, w / f), gh = std::max(1, h / f);
    const bool glow = style.glow > 0.0f && gw >= 4 && gh >= 4;
    if (glow) {
        small_.assign(size_t(gw) * size_t(gh) * size_t(ch), 0.0f);
        const float norm = style.glow * 3.0f / float(f * f);
        for (int y = 0; y < gh * f; ++y) {
            if (!dirty_[size_t(y)]) continue;
            const float* s = &acc_[size_t(y) * size_t(w) * size_t(ch)];
            float* d = &small_[size_t(y / f) * size_t(gw) * size_t(ch)];
            for (int gx = 0; gx < gw; ++gx)
                for (int c = 0; c < ch; ++c) {
                    float sum = 0.0f;
                    for (int k = 0; k < f; ++k) sum += s[size_t(gx * f + k) * size_t(ch) + size_t(c)];
                    d[size_t(gx) * size_t(ch) + size_t(c)] += sum * norm;
                }
        }
        for (int pass = 0; pass < 2; ++pass) {
            box_blur(small_, tmp_, gw, gh, ch, 2, false);
            box_blur(tmp_, small_, gw, gh, ch, 2, true);
        }
    }
    row_.resize(size_t(gw) * size_t(ch));
    // The glow's columns for each pixel column (bilinear), computed once.
    col_x0_.resize(size_t(w));
    col_w_.resize(size_t(w));
    for (int x = 0; x < w; ++x) {
        const float fx = std::clamp((float(x) + 0.5f) / float(f) - 0.5f, 0.0f, float(gw - 1));
        col_x0_[size_t(x)] = std::min(int(fx), gw - 2 < 0 ? 0 : gw - 2);
        col_w_[size_t(x)] = gw > 1 ? fx - float(col_x0_[size_t(x)]) : 0.0f;
    }
    const bool white = mul[0] == mul[1] && mul[1] == mul[2];
    const size_t step1 = gw > 1 ? size_t(ch) : 0;
    for (int y = 0; y < h; ++y) {
        uint32_t* o = out + size_t(y) * size_t(w);
        const float* a = &acc_[size_t(y) * size_t(w) * size_t(ch)];
        bool any_glow = false;
        if (glow) {
            // The glow row, interpolated between two rows of the small picture.
            const float fy = std::clamp((float(y) + 0.5f) / float(f) - 0.5f, 0.0f, float(gh - 1));
            const int y0 = int(fy), y1 = std::min(y0 + 1, gh - 1);
            const float wy = fy - float(y0);
            const float* r0 = &small_[size_t(y0) * size_t(gw) * size_t(ch)];
            const float* r1 = &small_[size_t(y1) * size_t(gw) * size_t(ch)];
            for (size_t i = 0; i < row_.size(); ++i) {
                row_[i] = r0[i] + (r1[i] - r0[i]) * wy;
                any_glow = any_glow || row_[i] > 1e-4f;
            }
        }
        if (!any_glow && !dirty_[size_t(y)]) {
            std::fill(o, o + w, 0u);
            continue;
        }
        for (int x = 0; x < w; ++x) {
            float v[3];
            for (int c = 0; c < ch; ++c) v[c] = a[size_t(x) * size_t(ch) + size_t(c)];
            if (any_glow) {
                const float* g = &row_[size_t(col_x0_[size_t(x)]) * size_t(ch)];
                const float wx = col_w_[size_t(x)];
                for (int c = 0; c < ch; ++c) v[c] += g[c] + (g[size_t(c) + step1] - g[c]) * wx;
            }
            if (mono) {
                if (white) {
                    const uint32_t t = tone(v[0] * mul[0]);
                    o[x] = t << 16 | t << 8 | t;
                } else {
                    o[x] = tone(v[0] * mul[0]) << 16 | tone(v[0] * mul[1]) << 8 | tone(v[0] * mul[2]);
                }
            } else {
                o[x] = tone(v[0] * mul[0]) << 16 | tone(v[1] * mul[1]) << 8 | tone(v[2] * mul[2]);
            }
        }
    }
}

} // namespace ae
