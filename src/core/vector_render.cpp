// Vector monitor renderer. See vector_render.h.
#include "core/vector_render.h"

#include "core/persistence.h"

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
// Less light than this gives a black pixel once toned: the glow stops there.
constexpr float kFaint = 0.5f / kToneScale;
inline uint32_t tone(float v) {
    const int i = int(v * kToneScale + 0.5f);
    return tone_table()[size_t(std::clamp(i, 0, kToneSteps))];
}

// One pass of a box blur of radius `r` along rows or columns, `ch`
// channels, for the lines (rows or columns) l0..l1-1; `out` already sized.
void box_blur(const std::vector<float>& in, std::vector<float>& out, int w, int h, int ch, int r, bool vertical,
              int l0, int l1) {
    const int n = vertical ? h : w;
    const float k = 1.0f / float(2 * r + 1);
    for (int l = l0; l < l1; ++l) {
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

void VectorRenderer::line(float x0, float y0, float x1, float y1, const float* rgb, float hw, int row0, int row1) {
    const float reach = hw + 1.0f;
    const int ax = std::max(0, int(std::floor(std::min(x0, x1) - reach)));
    const int bx = std::min(w_ - 1, int(std::ceil(std::max(x0, x1) + reach)));
    const int ay = std::max(row0, int(std::floor(std::min(y0, y1) - reach)));
    const int by = std::min(row1 - 1, int(std::ceil(std::max(y0, y1) + reach)));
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

// About a pixel and a half at 1080 lines: the beam's width on the tube.
float VectorRenderer::half_width(const Style& style, int h) {
    return style.width > 0.0f ? style.width * 0.5f : std::max(0.55f, float(h) / 1000.0f * 0.8f);
}

void VectorRenderer::render(const VectorList& lines, float pic_w, float pic_h, uint32_t* out, int w, int h,
                            const Style& style, std::vector<uint32_t>* trail) {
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
    const size_t row = size_t(w) * size_t(ch);
    bool fresh = false;
    if (w != w_ || h != h_ || ch != ch_ || acc_.size() != n) {
        w_ = w;
        h_ = h;
        ch_ = ch;
        acc_.assign(n, 0.0f);
        dirty_.assign(size_t(h), 0);
        fresh = true;
    }
    const int f = 4; // the glow's scale
    // Bands of rows, a multiple of the glow's scale high, a few per thread.
    const int bands = std::max(1, std::min(pool_.width() * 4, h / (8 * f)));
    const int band_h = ((h + bands - 1) / bands + f - 1) / f * f;
    auto band_rows = [&](int b, int& y0, int& y1) {
        y0 = std::min(h, b * band_h);
        y1 = std::min(h, y0 + band_h);
    };

    const float sx = float(w) / pic_w, sy = float(h) / pic_h;
    const float hw = half_width(style, h);
    const float tint[3] = {float(style.tint >> 16 & 0xFF) / 255.0f, float(style.tint >> 8 & 0xFF) / 255.0f,
                           float(style.tint & 0xFF) / 255.0f};
    struct Scaled {
        float x0, y0, x1, y1, c[3], hw;
    };
    std::vector<Scaled> todo;
    todo.reserve(lines.size());
    for (const VectorLine& l : lines) {
        float k = l.intensity * style.gain;
        if (k <= 0.0f) continue;
        const bool dot = std::fabs(l.x1 - l.x0) < 0.5f && std::fabs(l.y1 - l.y0) < 0.5f;
        if (dot) k *= style.dot_gain;
        Scaled sc{l.x0 * sx, l.y0 * sy, l.x1 * sx, l.y1 * sy, {k, 0.0f, 0.0f}, dot ? hw * 1.25f : hw};
        if (!mono) {
            sc.c[0] = float(l.rgb >> 16 & 0xFF) / 255.0f * k;
            sc.c[1] = float(l.rgb >> 8 & 0xFF) / 255.0f * k;
            sc.c[2] = float(l.rgb & 0xFF) / 255.0f * k;
        }
        todo.push_back(sc);
    }

    // The glow: the picture at a quarter of its size, blurred, added back.
    const int gw = std::max(1, w / f), gh = std::max(1, h / f);
    const bool glow = style.glow > 0.0f && gw >= 4 && gh >= 4;
    if (glow) {
        small_.assign(size_t(gw) * size_t(gh) * size_t(ch), 0.0f);
        tmp_.assign(small_.size(), 0.0f);
    }
    const float norm = style.glow * 3.0f / float(f * f);

    // 1. Each band: clear the rows drawn last time, draw the lines' part in
    // the band, shrink it for the glow.
    pool_.run(bands, [&](int b) {
        int y0, y1;
        band_rows(b, y0, y1);
        if (!fresh)
            for (int y = y0; y < y1; ++y)
                if (dirty_[size_t(y)]) {
                    std::memset(&acc_[size_t(y) * row], 0, row * sizeof(float));
                    dirty_[size_t(y)] = 0;
                }
        for (const Scaled& l : todo) {
            const float top = std::min(l.y0, l.y1) - l.hw - 1.0f, bottom = std::max(l.y0, l.y1) + l.hw + 1.0f;
            if (bottom < float(y0) || top > float(y1)) continue;
            line(l.x0, l.y0, l.x1, l.y1, l.c, l.hw, y0, y1);
        }
        if (!glow) return;
        for (int y = y0; y < std::min(y1, gh * f); ++y) {
            if (!dirty_[size_t(y)]) continue;
            const float* s = &acc_[size_t(y) * row];
            float* d = &small_[size_t(y / f) * size_t(gw) * size_t(ch)];
            for (int gx = 0; gx < gw; ++gx)
                for (int c = 0; c < ch; ++c) {
                    float sum = 0.0f;
                    for (int k = 0; k < f; ++k) sum += s[size_t(gx * f + k) * size_t(ch) + size_t(c)];
                    d[size_t(gx) * size_t(ch) + size_t(c)] += sum * norm;
                }
        }
    });

    // 2. The blur, rows then columns, twice.
    if (glow) {
        const int pieces = pool_.width() * 2;
        auto split = [&](int count, int i, int& a, int& b) {
            a = count * i / pieces;
            b = count * (i + 1) / pieces;
        };
        for (int pass = 0; pass < 2; ++pass) {
            pool_.run(pieces, [&](int i) {
                int a, b;
                split(gh, i, a, b);
                box_blur(small_, tmp_, gw, gh, ch, 2, false, a, b);
            });
            pool_.run(pieces, [&](int i) {
                int a, b;
                split(gw, i, a, b);
                box_blur(tmp_, small_, gw, gh, ch, 2, true, a, b);
            });
        }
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
    // The glow's columns for each pixel column (bilinear): they depend on the
    // width only, so they are kept from one picture to the next.
    if (cols_w_ != w) {
        col_x0_.resize(size_t(w));
        col_w_.resize(size_t(w));
        for (int x = 0; x < w; ++x) {
            const float fx = std::clamp((float(x) + 0.5f) / float(f) - 0.5f, 0.0f, float(gw - 1));
            col_x0_[size_t(x)] = std::min(int(fx), gw - 2 < 0 ? 0 : gw - 2);
            col_w_[size_t(x)] = gw > 1 ? fx - float(col_x0_[size_t(x)]) : 0.0f;
        }
        cols_w_ = w;
    }
    // The phosphor's afterglow, as apply_persistence: each channel keeps the
    // brighter of the new pixel and the previous one faded.
    const bool fade = style.afterglow > 0 && trail;
    // The level's decay per 1/60 s (persistence.h) as a time constant; red,
    // green and blue fade at their own pace (blue fastest).
    uint32_t decay[3] = {0, 0, 0}; // per channel, 1/256 steps: blue, green, red (byte order)
    if (fade) {
        const float tau = -1.0f / (60.0f * std::log(persistence_decay(style.afterglow)));
        const float dt = std::clamp(style.dt, 0.0f, 0.25f);
        const float share[3] = {0.7f, 0.9f, 1.0f};
        for (int c = 0; c < 3; ++c)
            decay[c] = uint32_t(std::clamp(std::exp(-dt / (tau * share[c])), 0.0f, 1.0f) * 256.0f + 0.5f);
    }
    if (trail && trail->size() != size_t(w) * size_t(h)) trail->assign(size_t(w) * size_t(h), 0);
    const bool white = mul[0] == mul[1] && mul[1] == mul[2];
    const size_t step1 = gw > 1 ? size_t(ch) : 0;
    if (rows_.size() < size_t(bands)) rows_.resize(size_t(bands));

    // 3. Each band: the lines plus the glow, toned, faded with the trail.
    pool_.run(bands, [&](int b) {
        int y0, y1;
        band_rows(b, y0, y1);
        std::vector<float>& grow = rows_[size_t(b)];
        grow.resize(size_t(gw) * size_t(ch));
        for (int y = y0; y < y1; ++y) {
            uint32_t* o = out + size_t(y) * size_t(w);
            uint32_t* tr = trail ? trail->data() + size_t(y) * size_t(w) : nullptr;
            const float* a = &acc_[size_t(y) * row];
            bool any_glow = false;
            if (glow) {
                // The glow row, interpolated between two rows of the small picture.
                const float fy = std::clamp((float(y) + 0.5f) / float(f) - 0.5f, 0.0f, float(gh - 1));
                const int r0i = int(fy), r1i = std::min(r0i + 1, gh - 1);
                const float wy = fy - float(r0i);
                const float* r0 = &small_[size_t(r0i) * size_t(gw) * size_t(ch)];
                const float* r1 = &small_[size_t(r1i) * size_t(gw) * size_t(ch)];
                for (size_t i = 0; i < grow.size(); ++i) {
                    grow[i] = r0[i] + (r1[i] - r0[i]) * wy;
                    // Too faint to show: skipped below.
                    if (grow[i] < kFaint) grow[i] = 0.0f;
                    else any_glow = true;
                }
            }
            const bool lit = dirty_[size_t(y)] != 0;
            if (!any_glow && !lit) {
                std::fill(o, o + w, 0u);
            } else {
                for (int x = 0; x < w; ++x) {
                    float v[3] = {0.0f, 0.0f, 0.0f};
                    if (lit)
                        for (int c = 0; c < ch; ++c) v[c] = a[size_t(x) * size_t(ch) + size_t(c)];
                    if (any_glow) {
                        const float* g = &grow[size_t(col_x0_[size_t(x)]) * size_t(ch)];
                        if (g[0] != 0.0f || g[step1] != 0.0f || ch > 1) {
                            const float wx = col_w_[size_t(x)];
                            for (int c = 0; c < ch; ++c) v[c] += g[c] + (g[size_t(c) + step1] - g[c]) * wx;
                        }
                    }
                    if (mono) {
                        if (v[0] <= 0.0f) {
                            o[x] = 0;
                        } else if (white) {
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
            if (!tr) continue;
            if (!fade) {
                std::copy(o, o + w, tr);
                continue;
            }
            for (int x = 0; x < w; ++x) {
                const uint32_t cur = o[x], old = tr[x];
                if (old == 0 || cur == 0xFFFFFF) { // nothing to fade: the common case
                    tr[x] = cur;
                    continue;
                }
                uint32_t mix = 0;
                for (int c = 0, sh = 0; c < 3; ++c, sh += 8) {
                    const uint32_t now = (cur >> sh) & 0xFF;
                    const uint32_t old_c = std::min(255u, (((old >> sh) & 0xFF) * decay[c]) >> 8);
                    mix |= std::max(now, old_c) << sh;
                }
                o[x] = mix;
                tr[x] = mix;
            }
        }
    });
}

bool VectorRenderer::render_spilt(const VectorList& lines, float pic_w, float pic_h, int w, int h, int margin, Style style,
                                  std::vector<uint32_t>& out, SpillBox& box) {
    box = {};
    spilt_.clear();
    const float sx = float(w) / pic_w, sy = float(h) / pic_h;
    constexpr int kGlowReach = 24; // two blurs of 5 pixels each way, at a quarter of the size
    for (VectorLine l : lines) {
        if (!l.burst || l.intensity <= 0.0f) continue;
        l.x0 *= sx;
        l.x1 *= sx;
        l.y0 *= sy;
        l.y1 *= sy;
        int x0 = int(std::floor(std::min(l.x0, l.x1))) - kGlowReach, x1 = int(std::ceil(std::max(l.x0, l.x1))) + kGlowReach;
        int y0 = int(std::floor(std::min(l.y0, l.y1))) - kGlowReach, y1 = int(std::ceil(std::max(l.y0, l.y1))) + kGlowReach;
        if (x0 >= 0 && y0 >= 0 && x1 <= w && y1 <= h) continue;
        x0 = std::max(x0, 1 - margin);
        y0 = std::max(y0, 1 - margin);
        x1 = std::min(x1, w + margin - 1);
        y1 = std::min(y1, h + margin - 1);
        if (x0 >= x1 || y0 >= y1) continue;
        box.add(x0, y0, x1, y1);
        spilt_.push_back(l);
    }
    if (box.empty()) return false;
    for (VectorLine& l : spilt_) {
        l.x0 -= float(box.x0);
        l.x1 -= float(box.x0);
        l.y0 -= float(box.y0);
        l.y1 -= float(box.y0);
    }
    style.width = 2.0f * half_width(style, h);
    style.afterglow = 0; // the caller's (SpillGlow)
    out.resize(size_t(box.width()) * size_t(box.height()));
    render(spilt_, float(box.width()), float(box.height()), out.data(), box.width(), box.height(), style);
    fade_spilt(out, box, w, h, margin);
    return true;
}

} // namespace ae
