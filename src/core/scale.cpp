#include "core/scale.h"

#include <algorithm>

namespace ae {

namespace {

// Neighbours of (x, y), edges clamped:  A B C / D E F / G H I.
struct Around {
    uint8_t a, b, c, d, e, f, g, h, i;
};

inline Around around(const uint8_t* s, int w, int h, int x, int y) {
    const int xl = std::max(x - 1, 0), xr = std::min(x + 1, w - 1);
    const uint8_t* up = s + size_t(std::max(y - 1, 0)) * size_t(w);
    const uint8_t* mid = s + size_t(y) * size_t(w);
    const uint8_t* dn = s + size_t(std::min(y + 1, h - 1)) * size_t(w);
    return {up[xl], up[x], up[xr], mid[xl], mid[x], mid[xr], dn[xl], dn[x], dn[xr]};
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

void scale2x(const uint8_t* src, int w, int h, uint8_t* dst) {
    const size_t ow = size_t(w) * 2;
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            Around p = around(src, w, h, x, y);
            uint8_t e0 = p.e, e1 = p.e, e2 = p.e, e3 = p.e;
            if (p.b != p.h && p.d != p.f) {
                if (p.d == p.b) e0 = p.d;
                if (p.b == p.f) e1 = p.f;
                if (p.d == p.h) e2 = p.d;
                if (p.h == p.f) e3 = p.f;
            }
            uint8_t* o = dst + size_t(y) * 2 * ow + size_t(x) * 2;
            o[0] = e0;
            o[1] = e1;
            o[ow] = e2;
            o[ow + 1] = e3;
        }
}

void scale3x(const uint8_t* src, int w, int h, uint8_t* dst) {
    const size_t ow = size_t(w) * 3;
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            Around p = around(src, w, h, x, y);
            uint8_t o9[9] = {p.e, p.e, p.e, p.e, p.e, p.e, p.e, p.e, p.e};
            if (p.b != p.h && p.d != p.f) {
                const uint8_t A = p.a, B = p.b, C = p.c, D = p.d, E = p.e, F = p.f, G = p.g, H = p.h, I = p.i;
                o9[0] = D == B ? D : E;
                o9[1] = (D == B && E != C) || (B == F && E != A) ? B : E;
                o9[2] = B == F ? F : E;
                o9[3] = (D == B && E != G) || (D == H && E != A) ? D : E;
                o9[5] = (B == F && E != I) || (H == F && E != C) ? F : E;
                o9[6] = D == H ? D : E;
                o9[7] = (D == H && E != I) || (H == F && E != G) ? H : E;
                o9[8] = H == F ? F : E;
            }
            uint8_t* o = dst + size_t(y) * 3 * ow + size_t(x) * 3;
            for (int r = 0; r < 3; ++r)
                for (int c = 0; c < 3; ++c) o[size_t(r) * ow + size_t(c)] = o9[r * 3 + c];
        }
}

void smooth(const uint8_t* src, int w, int h, int level, std::vector<uint8_t>& dst) {
    const int k = smooth_factor(level);
    dst.resize(size_t(w) * size_t(h) * size_t(k) * size_t(k));
    switch (level) {
    case 1: scale2x(src, w, h, dst.data()); break;
    case 2: scale3x(src, w, h, dst.data()); break;
    case 3: {
        std::vector<uint8_t> mid(size_t(w) * size_t(h) * 4);
        scale2x(src, w, h, mid.data());
        scale2x(mid.data(), w * 2, h * 2, dst.data());
        break;
    }
    default: std::copy(src, src + size_t(w) * size_t(h), dst.begin()); break;
    }
}

} // namespace ae
