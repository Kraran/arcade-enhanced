#include "core/scale.h"

#include <algorithm>

namespace ae {

namespace {

// Neighbours of (x, y), edges clamped:  A B C / D E F / G H I.
template <class T>
struct Around {
    T a, b, c, d, e, f, g, h, i;
};

template <class T>
inline Around<T> around(const T* s, int w, int h, int x, int y) {
    const int xl = std::max(x - 1, 0), xr = std::min(x + 1, w - 1);
    const T* up = s + size_t(std::max(y - 1, 0)) * size_t(w);
    const T* mid = s + size_t(y) * size_t(w);
    const T* dn = s + size_t(std::min(y + 1, h - 1)) * size_t(w);
    return {up[xl], up[x], up[xr], mid[xl], mid[x], mid[xr], dn[xl], dn[x], dn[xr]};
}

// The rules only ever compare pixels for equality, so they work the same on
// bytes (the 1-bit pictures) and on 32-bit colours.
template <class T>
void scale2x_t(const T* src, int w, int h, T* dst) {
    // A copy with a one pixel border (edges repeated) avoids clamping in the loop.
    const size_t pw = size_t(w) + 2;
    thread_local std::vector<T> pad;
    pad.resize(pw * size_t(h + 2));
    for (int y = -1; y <= h; ++y) {
        const T* row = src + size_t(std::clamp(y, 0, h - 1)) * size_t(w);
        T* d = pad.data() + size_t(y + 1) * pw;
        d[0] = row[0];
        std::copy(row, row + w, d + 1);
        d[pw - 1] = row[w - 1];
    }
    const size_t ow = size_t(w) * 2;
    for (int y = 0; y < h; ++y) {
        const T* up = pad.data() + size_t(y) * pw + 1;
        const T* mid = up + pw;
        const T* dn = mid + pw;
        T* o0 = dst + size_t(y) * 2 * ow;
        T* o1 = o0 + ow;
        for (int x = 0; x < w; ++x) {
            const T b = up[x], d = mid[x - 1], e = mid[x], f = mid[x + 1], hh = dn[x];
            T e0 = e, e1 = e, e2 = e, e3 = e;
            if (b != hh && d != f) {
                if (d == b) e0 = d;
                if (b == f) e1 = f;
                if (d == hh) e2 = d;
                if (hh == f) e3 = f;
            }
            o0[2 * x] = e0;
            o0[2 * x + 1] = e1;
            o1[2 * x] = e2;
            o1[2 * x + 1] = e3;
        }
    }
}

template <class T>
void scale3x_t(const T* src, int w, int h, T* dst) {
    const size_t ow = size_t(w) * 3;
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            Around<T> p = around(src, w, h, x, y);
            T o9[9] = {p.e, p.e, p.e, p.e, p.e, p.e, p.e, p.e, p.e};
            if (p.b != p.h && p.d != p.f) {
                const T A = p.a, B = p.b, C = p.c, D = p.d, E = p.e, F = p.f, G = p.g, H = p.h, I = p.i;
                o9[0] = D == B ? D : E;
                o9[1] = (D == B && E != C) || (B == F && E != A) ? B : E;
                o9[2] = B == F ? F : E;
                o9[3] = (D == B && E != G) || (D == H && E != A) ? D : E;
                o9[5] = (B == F && E != I) || (H == F && E != C) ? F : E;
                o9[6] = D == H ? D : E;
                o9[7] = (D == H && E != I) || (H == F && E != G) ? H : E;
                o9[8] = H == F ? F : E;
            }
            T* o = dst + size_t(y) * 3 * ow + size_t(x) * 3;
            for (int r = 0; r < 3; ++r)
                for (int c = 0; c < 3; ++c) o[size_t(r) * ow + size_t(c)] = o9[r * 3 + c];
        }
}

template <class T>
void smooth_t(const T* src, int w, int h, int level, std::vector<T>& dst) {
    const int k = smooth_factor(level);
    dst.resize(size_t(w) * size_t(h) * size_t(k) * size_t(k));
    switch (level) {
    case 1: scale2x_t(src, w, h, dst.data()); break;
    case 2: scale3x_t(src, w, h, dst.data()); break;
    case 3: {
        thread_local std::vector<T> mid;
        mid.resize(size_t(w) * size_t(h) * 4);
        scale2x_t(src, w, h, mid.data());
        scale2x_t(mid.data(), w * 2, h * 2, dst.data());
        break;
    }
    default: std::copy(src, src + size_t(w) * size_t(h), dst.begin()); break;
    }
}

} // namespace

int smooth_factor(int level) {
    switch (level) {
    case 1: return 2;
    case 2: return 3;
    case 3: return 4;
    default: return 1;
    }
}

void scale2x(const uint8_t* src, int w, int h, uint8_t* dst) { scale2x_t(src, w, h, dst); }
void scale3x(const uint8_t* src, int w, int h, uint8_t* dst) { scale3x_t(src, w, h, dst); }
void smooth(const uint8_t* src, int w, int h, int level, std::vector<uint8_t>& dst) { smooth_t(src, w, h, level, dst); }

void scale2x(const uint32_t* src, int w, int h, uint32_t* dst) { scale2x_t(src, w, h, dst); }
void scale3x(const uint32_t* src, int w, int h, uint32_t* dst) { scale3x_t(src, w, h, dst); }
void smooth(const uint32_t* src, int w, int h, int level, std::vector<uint32_t>& dst) { smooth_t(src, w, h, level, dst); }

void enlarge_layer(const std::vector<uint32_t>& src, int w, int h, int level, int k, std::vector<uint32_t>& dst) {
    if (level > 0) {
        smooth(src.data(), w, h, level, dst);
        return;
    }
    dst.resize(size_t(w * k) * size_t(h * k));
    for (int y = 0; y < h; ++y) {
        uint32_t* line = &dst[size_t(y * k) * size_t(w * k)];
        for (int x = 0; x < w; ++x) std::fill_n(line + x * k, k, src[size_t(y * w + x)]);
        for (int i = 1; i < k; ++i) std::copy_n(line, w * k, line + i * w * k);
    }
}

} // namespace ae
