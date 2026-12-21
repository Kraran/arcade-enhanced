#include "core/phoenix_sky.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#if defined(_M_X64) || defined(__SSE2__)
#include <emmintrin.h>
#endif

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
    release();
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



bool PhoenixSky::install(Layer layer, const PhoenixSky& source, uint32_t seed) {
    if (!ready() || scale_ != source.scale_ || length_ != source.length_) return false;
    Overlay& dst = layer == Layer::Stars ? stars_ : front_;
    dst = {};
    // The supplied 1248 x 20265 strip loses three rows at its top, then
    // scales by 2/3. Only detach the matching repeated comet silhouettes.
    constexpr auto& centres = Comet::centres;
    constexpr int half = Comet::side / 2;
    bool detach = layer == Layer::Foreground && scale_ == 4 && length_ == 3377;
    if (layer == Layer::Foreground) comet_ = {};
    if (detach) {
        for (auto c : centres) {
            // Bright nucleus at lower left, transparent opposite corners.
            auto alpha = [&](int x, int y) {
                return source.pixels_[size_t(c.y + y) * width() + c.x + x] >> 24;
            };
            if (alpha(-27, 27) < 70 || alpha(25, 25) > 10 || alpha(-25, -25) > 10) detach = false;
        }
    }
    if (detach) {
        comet_.seed = seed;
        const auto c = centres[1];
        for (int y = c.y - half; y < c.y + half; ++y) {
            const auto* row = source.pixels_.data() + size_t(y) * width() + c.x - half;
            comet_.sprite.insert(comet_.sprite.end(), row, row + Comet::side);
        }
    }
    // Store only nonempty vertical pairs, including the leading edge of
    // each object. Fractional scrolling never needs a second sparse lookup.
    for (int y = 0; y < rows(); ++y) {
        dst.offsets.push_back(dst.samples.size());
        const auto* a = source.pixels_.data() + size_t(y) * width();
        const auto* b = y + 1 < rows() ? a + width() : a;
        int skip = -1;
        if (detach)
            for (auto c : centres)
                if (y >= c.y - half - 1 && y < c.y + half) skip = c.x;
        for (int x = 0; x < width(); ++x) {
            if (skip >= 0 && x >= skip - half && x < skip + half) continue;
            if ((a[x] | b[x]) >> 24) dst.samples.push_back({x, a[x], b[x]});
        }
    }
    dst.offsets.push_back(dst.samples.size());
    if (layer == Layer::Stars) {
        // Find bright cores once. Treat a plateau as one star, and give
        // its rays and halo the same phase so they move with the core.
        int count = 0;
        const int radius = 5 * scale_;
        for (int y = radius; y < rows() - radius; ++y) {
            for (size_t i = dst.offsets[y]; i < dst.offsets[y + 1]; ++i) {
                const auto& s = dst.samples[i];
                const auto peak = s.a >> 24;
                if (peak < 200 || s.x < radius || s.x >= width() - radius) continue;
                const auto* core = source.pixels_.data() + size_t(y) * width() + s.x;
                bool brightest = true;
                for (int dy = -scale_; dy <= scale_ && brightest; ++dy)
                    for (int dx = -scale_; dx <= scale_; ++dx) {
                        const int d = dy * width() + dx;
                        const auto a = core[d] >> 24;
                        if (a > peak || (a == peak && d < 0)) { brightest = false; break; }
                    }
                if (!brightest || ++count % 7 != 0) continue;
                const auto pulse = uint8_t(1 + (count / 7) % 16);
                for (int r = y - radius; r <= y + radius; ++r)
                    for (size_t j = dst.offsets[r]; j < dst.offsets[r + 1]; ++j)
                        if (std::abs(dst.samples[j].x - s.x) <= radius) dst.samples[j].pulse = pulse;
            }
        }
    }
    return true;
}

namespace {
inline uint32_t mix_pair(uint32_t a, uint32_t b, uint32_t f) {
    return (((a & 0xff00ffu) * (256 - f) + (b & 0xff00ffu) * f + 0x800080u) >> 8) & 0xff00ffu;
}
inline uint32_t interpolate(uint32_t a, uint32_t b, uint32_t f) {
    return mix_pair(a, b, f) | (mix_pair(a >> 8, b >> 8, f) << 8);
}

// One subpixel phase per plane per frame, even when crossing the seam.
// Row zero and the loop entry are identical after build().
struct Cursor {
    int row, loop;
    uint32_t fraction;
    Cursor(double pos, int scale, int length) {
        loop = (length - PhoenixSky::kLoopFrom) * scale;
        const double start = (length - PhoenixSky::kMiddle - pos) * scale;
        const double whole = std::floor(start);
        wrapped = whole < 0;
        row = wrapped ? int(std::fmod(whole, double(loop))) : int(whole);
        if (row < 0) row += loop;
        fraction = uint32_t((start - whole) * 256 + 0.5);
    }
    void advance(int count) {
        row += count;
        if (wrapped && row >= loop) row -= loop;
    }
    void next() { advance(1); }
    bool wrapped = false;
};
} // namespace

void PhoenixSky::Overlay::blend(uint32_t* line, int row, uint32_t fraction, const uint32_t* pulses) const {
    for (size_t i = offsets[row]; i < offsets[row + 1]; ++i) {
        const auto& s = samples[i];
        uint32_t p = interpolate(s.a, s.b, fraction);
        if (s.pulse && pulses) {
            const uint32_t gain = pulses[s.pulse];
            if (gain <= 256) p = interpolate(0, p, gain);
            else {
                // Raise the halo together with the core, keeping the
                // premultiplied channels bounded even at peak brightness.
                auto boost = [gain](uint32_t c) { return std::min(255u, ((c & 255) * gain + 128) >> 8); };
                p = boost(p) | (boost(p >> 8) << 8) | (boost(p >> 16) << 16) | (boost(p >> 24) << 24);
            }
        }
        const uint32_t alpha = p >> 24;
        auto& dst = line[s.x];
        dst = 0xff000000u | ((p & 0xffffffu) + (interpolate(dst, 0, alpha + (alpha >> 7)) & 0xffffffu));
    }
}

// Cross each original centre when its strip row reaches screen centre.
// Use unfolded foreground distance, so a wrap cannot restart a flight.
PhoenixSky::Comet::Flight PhoenixSky::Comet::flight(double position, int length) const {
    if (sprite.empty()) return {};
    const double loop = length - kLoopFrom;
    for (auto c : centres) {
        const double offset = position - (length - c.y / 4.0);
        const double lap = std::max(0.0, std::round(offset / loop));
        const double delta = offset - lap * loop;
        if (std::abs(delta) > 120) continue;
        uint32_t state = seed + uint32_t(lap) * 0x9e3779b9u + uint32_t(c.y);
        state ^= state >> 16;
        state *= 0x7feb352du;
        state ^= state >> 15;
        const int direction = (state & 1) ? 1 : -1;
        const double speed = 7.0 + ((state >> 8) & 255) / 128.0;
        const double slope = 0.15 + ((state >> 16) & 255) / 1280.0;
        const double x = c.x + direction * delta * speed;
        if (x < -60 || x > kWidth * 4 + 60) continue;
        const double angle = 0.755 - std::atan(slope);
        return {x, kMiddle * 4 + delta * speed * slope, std::cos(angle), std::sin(angle), direction};
    }
    return {};
}
void PhoenixSky::Comet::blend(uint32_t* line, int y, const Flight& f) const {
    const double dy = y - f.y;
    if (!f.direction || std::abs(dy) > 60) return;
    const int end = std::min(kWidth * 4, int(f.x) + 61);
    for (int x = std::max(0, int(f.x) - 60); x < end; ++x) {
        const double dx = (f.x - x) * f.direction;
        const double sx = (side - 1) * 0.5 + dx * f.cosine + dy * f.sine;
        const double sy = (side - 1) * 0.5 - dx * f.sine + dy * f.cosine;
        if (sx < 0 || sy < 0 || sx >= side - 1 || sy >= side - 1) continue;
        const auto* p = sprite.data() + int(sy) * side + int(sx);
        const auto fx = uint32_t((sx - int(sx)) * 256);
        const auto fy = uint32_t((sy - int(sy)) * 256);
        const auto colour = interpolate(interpolate(p[0], p[1], fx),
                                        interpolate(p[side], p[side + 1], fx), fy);
        const auto alpha = colour >> 24;
        if (alpha) line[x] = 0xff000000u | ((colour & 0xffffffu) +
            (interpolate(line[x], 0, alpha + (alpha >> 7)) & 0xffffffu));
    }
}

void PhoenixSky::paint_rows(uint32_t* dst, const uint8_t* mask, double position, double frame, int first, int last) const {
    if (!ready() || width() > kWidth * 4 || first < 0 || last > kLines * scale_ || first >= last) return;
    const bool layered = parallax();
    position = std::max(0.0, position);
    Cursor bg(position * (layered ? 0.25 : 1.0), scale_, length_);
    Cursor stars(position * 0.55, scale_, length_), front(position, scale_, length_);
    const int w = width();

    const auto flight = comet_.flight(position, length_);
    uint32_t pulses[17] = {};
    if (layered)
        for (int i = 1; i <= 16; ++i) {
            // Smooth, independent cycles of about 2–4 seconds at 60 Hz.
            const double phase = frame * (0.026 + i * 0.0016) + i * 2.4;
            double gain = 238.0 - 18.0 * std::sin(phase);
            // One soft, randomly timed glint per group per five seconds.
            // Hash game time rather than advancing an RNG per band/refresh.
            const double clock = std::max(0.0, frame) + i * 137.0;
            const auto cycle = uint32_t(clock / 300.0);
            uint32_t bits = comet_.seed ^ (uint32_t(i) * 0x9e3779b9u) ^ (cycle * 0x85ebca6bu);
            bits ^= bits >> 16;
            bits *= 0x7feb352du;
            bits ^= bits >> 15;
            const double centre = 48.0 + (bits & 65535u) * (204.0 / 65535.0);
            const double radius = 30.0 + ((bits >> 16) & 15u);
            const double u = (clock - cycle * 300.0 - centre) / radius;
            if (std::abs(u) < 1.0) {
                const double envelope = 1.0 - u * u;
                gain += (160.0 + (bits >> 26)) * envelope * envelope;
            }
            pulses[i] = uint32_t(gain + 0.5);
        }
    uint32_t line[kWidth * 4];
    bg.advance(first);
    stars.advance(first);
    front.advance(first);
    dst += first * w;
    mask += first * w;
    for (int y = first; y < last; ++y, dst += w, mask += w) {
        const auto* a = pixels_.data() + size_t(bg.row) * w;
        const auto* b = bg.row + 1 < rows() ? a + w : a;
#if defined(_M_X64) || defined(__SSE2__)
        // Width is always a multiple of four. Keep all four channels in
        // 16-bit lanes until rounding, exactly as in the scalar path.
        const auto f = _mm_set1_epi16(short(bg.fraction));
        const auto zero = _mm_setzero_si128();
        auto lerp = [f](__m128i u, __m128i v) {
            auto d = _mm_mullo_epi16(_mm_sub_epi16(v, u), f);
            return _mm_srli_epi16(_mm_add_epi16(_mm_slli_epi16(u, 8), _mm_add_epi16(d, _mm_set1_epi16(128))), 8);
        };
        for (int x = 0; x < w; x += 4) {
            auto u = _mm_loadu_si128(reinterpret_cast<const __m128i*>(a + x));
            auto v = _mm_loadu_si128(reinterpret_cast<const __m128i*>(b + x));
            auto lo = lerp(_mm_unpacklo_epi8(u, zero), _mm_unpacklo_epi8(v, zero));
            auto hi = lerp(_mm_unpackhi_epi8(u, zero), _mm_unpackhi_epi8(v, zero));
            _mm_storeu_si128(reinterpret_cast<__m128i*>(line + x), _mm_packus_epi16(lo, hi));
        }
#else
        for (int x = 0; x < w; ++x) line[x] = interpolate(a[x], b[x], bg.fraction);
#endif
        if (layered) {
            stars_.blend(line, stars.row, stars.fraction, pulses);
            front_.blend(line, front.row, front.fraction);
            comet_.blend(line, y, flight);
            stars.next();
            front.next();
        }
        bg.next();
#if defined(_M_X64) || defined(__SSE2__)
        // Screen blend four pixels at a time. For byte products, floor(p/255)
        // is exactly (p + 1 + (p >> 8)) >> 8. Keep the game mask authoritative.
        const auto opaque = _mm_set1_epi32(int(0xff000000u));
        auto screen = [](__m128i u, __m128i v) {
            const auto p = _mm_mullo_epi16(u, v);
            const auto div = _mm_srli_epi16(_mm_add_epi16(_mm_add_epi16(p, _mm_set1_epi16(1)), _mm_srli_epi16(p, 8)), 8);
            return _mm_sub_epi16(_mm_add_epi16(u, v), div);
        };
        for (int x = 0; x < w; x += 4) {
            uint32_t flags;
            std::memcpy(&flags, mask + x, sizeof flags);
            if (!flags) continue;
            const auto game = _mm_loadu_si128(reinterpret_cast<const __m128i*>(dst + x));
            auto colour = _mm_loadu_si128(reinterpret_cast<const __m128i*>(line + x));
            if (_mm_movemask_epi8(_mm_cmpeq_epi32(_mm_or_si128(game, opaque), opaque)) != 0xffff) {
                const auto lo = screen(_mm_unpacklo_epi8(game, zero), _mm_unpacklo_epi8(colour, zero));
                const auto hi = screen(_mm_unpackhi_epi8(game, zero), _mm_unpackhi_epi8(colour, zero));
                colour = _mm_packus_epi16(lo, hi);
            }
            colour = _mm_or_si128(colour, opaque);
            if (flags != 0x01010101u) {
                const auto m = _mm_cmpeq_epi8(_mm_cvtsi32_si128(int(flags)), zero);
                const auto words = _mm_unpacklo_epi8(m, m);
                const auto keep = _mm_unpacklo_epi16(words, words);
                colour = _mm_or_si128(_mm_and_si128(keep, game), _mm_andnot_si128(keep, colour));
            }
            _mm_storeu_si128(reinterpret_cast<__m128i*>(dst + x), colour);
        }
#else
        for (int group = 0; group < w; group += 4) {
            uint32_t flags;
            std::memcpy(&flags, mask + group, sizeof flags);
            if (!flags) continue;
            if (flags == 0x01010101u &&
                !((dst[group] | dst[group + 1] | dst[group + 2] | dst[group + 3]) & 0xffffffu)) {
                std::memcpy(dst + group, line + group, 4 * sizeof(uint32_t));
                continue;
            }
            for (int x = group; x < group + 4; ++x) {
                if (!mask[x]) continue;
                const uint32_t q = line[x], o = dst[x];
                if (!(o & 0xffffffu)) {
                    dst[x] = 0xff000000u | q;
                    continue;
                }
                // Preserve light from the game's halos and trails above all planes.
                auto ch = [&](int sh) {
                    const uint32_t u = (o >> sh) & 255, v = (q >> sh) & 255;
                    return (u + v - u * v / 255) << sh;
                };
                dst[x] = 0xff000000u | ch(16) | ch(8) | ch(0);
            }
        }
#endif
    }
}

} // namespace ae
