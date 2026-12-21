#include "core/persistence.h"

#include <algorithm>
#include <cmath>
#if defined(_M_X64) || defined(__SSE2__)
#include <emmintrin.h>
#endif

namespace ae {

float persistence_decay(int level) {
    level = std::clamp(level, 0, 10);
    return level == 0 ? 0.0f : 0.45f + 0.05f * float(level); // 0.50 .. 0.95
}

void apply_persistence(uint32_t* frame, size_t n, int level, std::vector<uint32_t>& trail) {
    if (trail.size() != n) trail.assign(n, 0);
    if (level <= 0) {
        std::copy(frame, frame + n, trail.begin());
        return;
    }
    // Fixed point: decay in 1/256 steps.
    const uint32_t k = uint32_t(persistence_decay(level) * 256.0f + 0.5f);
    for (size_t i = 0; i < n; ++i) {
        const uint32_t cur = frame[i], old = trail[i];
        if (old == 0 || cur == 0xFFFFFF) { // nothing to fade: the common case
            trail[i] = cur;
            continue;
        }
        uint32_t out = 0;
        for (int s = 0; s < 24; s += 8) {
            const uint32_t c = (cur >> s) & 0xFF;
            const uint32_t o = (((old >> s) & 0xFF) * k) >> 8;
            out |= std::max(c, o) << s;
        }
        frame[i] = out;
        trail[i] = out;
    }
}

uint32_t persistence_factor(int level, float dt) {
    const float decay = persistence_decay(level);
    if (decay <= 0.0f) return 0;
    // As VectorRenderer: the decay per 1/60 s as a time constant.
    const float tau = -1.0f / (60.0f * std::log(decay));
    dt = std::clamp(dt, 0.0f, 0.25f);
    return uint32_t(std::clamp(std::exp(-dt / tau), 0.0f, 1.0f) * 65536.0f + 0.5f);
}

uint32_t persistence_fade(uint32_t cur, uint32_t& shown, uint32_t& rest, uint32_t factor) {
    const uint32_t old = (shown << 8) | rest; // 8.8 fixed point
    const uint32_t faded = uint32_t((uint64_t(old) * factor) >> 16);
    const uint32_t next = std::max(cur << 8, faded);
    shown = next >> 8;
    rest = next & 0xFF;
    return shown;
}

void apply_persistence(uint32_t* frame, size_t n, int level, std::vector<uint32_t>& trail, float dt,
                       std::vector<uint32_t>& rest) {
    if (trail.size() != n) trail.assign(n, 0);
    if (rest.size() != n) rest.assign(n, 0);
    if (level <= 0) {
        std::copy(frame, frame + n, trail.begin());
        std::fill(rest.begin(), rest.end(), 0u);
        return;
    }
    apply_persistence_range(frame, n, trail.data(), rest.data(), persistence_factor(level, dt));
}

void apply_persistence_range(uint32_t* frame, size_t n, uint32_t* trail, uint32_t* rest, uint32_t k) {
    size_t i = 0;
#if defined(_M_X64) || defined(__SSE2__)
    // Pack the fractional and visible bytes into 8.8 words. Unsigned
    // multiply-high gives exactly the scalar decay. 65536 needs 17 bits.
    if (k < 65536) {
        const auto factor = _mm_set1_epi16(short(k));
        const auto rgb = _mm_set1_epi32(0xffffff);
        const auto zero = _mm_setzero_si128();
        const auto low = _mm_set1_epi16(255);
        for (; i + 4 <= n; i += 4) {
            const auto cur = _mm_loadu_si128(reinterpret_cast<const __m128i*>(frame + i));
            const auto old = _mm_loadu_si128(reinterpret_cast<const __m128i*>(trail + i));
            const auto clear = _mm_or_si128(_mm_cmpeq_epi32(_mm_and_si128(old, rgb), zero), _mm_cmpeq_epi32(cur, rgb));
            if (_mm_movemask_epi8(clear) == 0xffff) {
                _mm_storeu_si128(reinterpret_cast<__m128i*>(trail + i), cur);
                _mm_storeu_si128(reinterpret_cast<__m128i*>(rest + i), zero);
                continue;
            }
            const auto sub = _mm_loadu_si128(reinterpret_cast<const __m128i*>(rest + i));
            const auto a = _mm_mulhi_epu16(_mm_unpacklo_epi8(sub, old), factor);
            const auto b = _mm_mulhi_epu16(_mm_unpackhi_epi8(sub, old), factor);
            const auto shown = _mm_packus_epi16(_mm_srli_epi16(a, 8), _mm_srli_epi16(b, 8));
            const auto fraction = _mm_packus_epi16(_mm_and_si128(a, low), _mm_and_si128(b, low));
            const auto keep = _mm_andnot_si128(clear, rgb);
            const auto next = _mm_or_si128(_mm_and_si128(clear, cur), _mm_and_si128(keep, _mm_max_epu8(cur, shown)));
            const auto valid = _mm_cmpeq_epi8(next, shown);
            _mm_storeu_si128(reinterpret_cast<__m128i*>(rest + i), _mm_and_si128(keep, _mm_and_si128(valid, fraction)));
            _mm_storeu_si128(reinterpret_cast<__m128i*>(trail + i), next);
            _mm_storeu_si128(reinterpret_cast<__m128i*>(frame + i), next);
        }
    }
#endif
    for (; i < n; ++i) {
        const uint32_t cur = frame[i];
        uint32_t old = trail[i];
        if ((old & 0xFFFFFF) == 0 || cur == 0xFFFFFF) { // nothing to fade: the common case
            trail[i] = cur;
            rest[i] = 0;
            continue;
        }
        uint32_t old_rest = rest[i];
        uint32_t out = 0, out_rest = 0;
        for (int s = 0; s < 24; s += 8) {
            uint32_t shown = (old >> s) & 0xFF, r = (old_rest >> s) & 0xFF;
            out |= persistence_fade((cur >> s) & 0xFF, shown, r, k) << s;
            out_rest |= r << s;
        }
        frame[i] = out;
        trail[i] = out;
        rest[i] = out_rest;
    }
}

} // namespace ae
