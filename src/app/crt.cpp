#include "crt.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace ae {

namespace {

constexpr int kMaskW = 240, kMaskH = 64; // a multiple of 3 wide

SDL_Texture* make_target(SDL_Renderer* r, int w, int h, SDL_ScaleMode mode, SDL_PixelFormat format = SDL_PIXELFORMAT_XRGB8888) {
    SDL_Texture* t = SDL_CreateTexture(r, format, SDL_TEXTUREACCESS_TARGET, w, h);
    if (t) SDL_SetTextureScaleMode(t, mode);
    return t;
}

void destroy(SDL_Texture*& t) {
    if (t) SDL_DestroyTexture(t);
    t = nullptr;
}

float level(int v) { return float(std::clamp(v, 0, 10)) / 10.0f; }
float dark_part(int factor, float scan) { return std::max(1.0f, std::round(float(factor) * (0.25f + 0.2f * scan))); }
float curve_of(float curve) { return 0.08f * curve; }

// Where the curved screen puts the point (u, v) of the picture, 0 to 1 in it.
SDL_FPoint bent(float u, float v, float c, const SDL_FRect& dst) {
    const float x = u * 2 - 1, y = v * 2 - 1;
    return {dst.x + (x * (1 - c * y * y) + 1) * 0.5f * dst.w, dst.y + (y * (1 - c * x * x) + 1) * 0.5f * dst.h};
}

} // namespace

void Crt::release() {
    destroy(big_);
    destroy(half_);
    destroy(quarter_);
    destroy(mask_);
    destroy(around_);
    destroy(hide_);
    destroy(around_half_);
    destroy(around_quarter_);
    factor_ = w_ = h_ = 0;
}

bool Crt::ensure(SDL_Renderer* r, int game_w, int game_h, int factor, int one) {
    if (big_ && factor == factor_ && game_w == w_ && game_h == h_ && one == one_) return true;
    release();
    one_ = one;
    factor_ = factor;
    w_ = game_w;
    h_ = game_h;
    big_ = make_target(r, game_w * factor, game_h * factor, SDL_SCALEMODE_LINEAR);
    half_ = make_target(r, game_w / 2 / one_, game_h / 2 / one_, SDL_SCALEMODE_LINEAR);
    quarter_ = make_target(r, game_w / 4 / one_, game_h / 4 / one_, SDL_SCALEMODE_LINEAR);
    // A tile of many stripes: drawn tiled over the picture, a 3x1 texture
    // made one quad per 3 pixels (millions on a large picture).
    mask_ = SDL_CreateTexture(r, SDL_PIXELFORMAT_XRGB8888, SDL_TEXTUREACCESS_STATIC, kMaskW, kMaskH);
    if (mask_) {
        SDL_SetTextureScaleMode(mask_, SDL_SCALEMODE_NEAREST);
        SDL_SetTextureBlendMode(mask_, SDL_BLENDMODE_MOD);
    }
    mask_level_ = -1;
    return big_ && half_ && quarter_ && mask_;
}

void Crt::draw(SDL_Renderer* r, SDL_Texture* game, int game_w, int game_h, const SDL_FRect& dst,
               const CrtParams& p) {
    const int factor = p.factor > 0 ? p.factor : std::clamp(int(std::ceil(dst.h / float(game_h))), 3, 8);
    if (!ensure(r, game_w, game_h, factor, std::max(p.fineness, 1))) {
        SDL_RenderTexture(r, game, nullptr, &dst);
        return;
    }
    const float scan = level(p.scanlines), mask = level(p.mask), glow = level(p.glow), curve = level(p.curve),
                vig = level(p.vignette);
    const int bw = game_w * factor, bh = game_h * factor;

    SDL_Texture* const out = SDL_GetRenderTarget(r); // the canvas of a vertical screen

    // Glow source: the frame blurred by two linear downscales.
    if (glow > 0.0f) {
        SDL_SetRenderTarget(r, half_);
        SDL_RenderTexture(r, game, nullptr, nullptr);
        SDL_SetRenderTarget(r, quarter_);
        SDL_RenderTexture(r, half_, nullptr, nullptr);
    }

    // Sharp copy of the frame.
    SDL_SetRenderTarget(r, big_);
    SDL_SetTextureBlendMode(game, SDL_BLENDMODE_NONE);
    SDL_RenderTexture(r, game, nullptr, nullptr);
    SDL_SetTextureBlendMode(game, SDL_BLENDMODE_BLEND);

    // Scanlines: the lower part of every game line is darkened.
    if (scan > 0.0f) {
        const int count = game_h / one_, tall = factor * one_;
        const float dark = dark_part(tall, scan);
        if (lines_h_ != count || lines_w_ != game_w || lines_factor_ != factor || lines_dark_ != dark) {
            lines_.resize(static_cast<size_t>(count));
            for (int y = 0; y < count; ++y) lines_[size_t(y)] = {0, float((y + 1) * tall) - dark, float(bw), dark};
            lines_h_ = count;
            lines_w_ = game_w;
            lines_factor_ = factor;
            lines_dark_ = dark;
        }
        SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
        SDL_SetRenderDrawColor(r, 0, 0, 0, uint8_t(220.0f * scan));
        SDL_RenderFillRects(r, lines_.data(), int(lines_.size()));
    }

    // Phosphor mask: aperture-grille stripes, one column each.
    if (mask > 0.0f) {
        if (mask_level_ != p.mask) {
            const uint32_t lo = uint32_t(255.0f - 160.0f * mask);
            const uint32_t stripe[3] = {0xFFFF0000u | (lo << 8) | lo, 0xFF00FF00u | (lo << 16) | lo,
                                        0xFF0000FFu | (lo << 16) | (lo << 8)};
            std::vector<uint32_t> px(size_t(kMaskW) * kMaskH);
            for (size_t i = 0; i < px.size(); ++i) px[i] = stripe[(i % kMaskW) % 3];
            SDL_UpdateTexture(mask_, nullptr, px.data(), kMaskW * int(sizeof(uint32_t)));
            mask_level_ = p.mask;
        }
        SDL_FRect all{0, 0, float(bw), float(bh)};
        SDL_RenderTextureTiled(r, mask_, nullptr, 1.0f, &all);
    }

    // Halo, added on top: two blurred copies.
    if (glow > 0.0f) {
        SDL_SetTextureBlendMode(half_, SDL_BLENDMODE_ADD);
        SDL_SetTextureAlphaMod(half_, uint8_t(150.0f * glow));
        SDL_RenderTexture(r, half_, nullptr, nullptr);
        SDL_SetTextureBlendMode(quarter_, SDL_BLENDMODE_ADD);
        SDL_SetTextureAlphaMod(quarter_, uint8_t(180.0f * glow));
        SDL_RenderTexture(r, quarter_, nullptr, nullptr);
        SDL_SetTextureBlendMode(half_, SDL_BLENDMODE_NONE);
        SDL_SetTextureBlendMode(quarter_, SDL_BLENDMODE_NONE);
    }

    SDL_SetRenderTarget(r, out);

    SDL_SetTextureBlendMode(big_, p.additive ? SDL_BLENDMODE_ADD : SDL_BLENDMODE_NONE);
    if (curve <= 0.0f) {
        SDL_RenderTexture(r, big_, nullptr, &dst);
    } else {
        // Curved screen: a grid whose corners are pulled inwards.
        const int n = 32;
        const float c = curve_of(curve);
        if (mesh_idx_.empty()) {
            mesh_idx_.reserve(size_t(n * n * 6));
            for (int j = 0; j < n; ++j)
                for (int i = 0; i < n; ++i) {
                    int a = j * (n + 1) + i, b = a + 1, d = a + (n + 1), e = d + 1;
                    int q[6] = {a, b, e, a, e, d};
                    mesh_idx_.insert(mesh_idx_.end(), q, q + 6);
                }
        }
        if (mesh_.empty() || mesh_c_ != c || mesh_dst_.x != dst.x || mesh_dst_.y != dst.y || mesh_dst_.w != dst.w ||
            mesh_dst_.h != dst.h) {
            mesh_.clear();
            mesh_.reserve(size_t((n + 1) * (n + 1)));
            const SDL_FColor white{1, 1, 1, 1};
            for (int j = 0; j <= n; ++j)
                for (int i = 0; i <= n; ++i) {
                    float u = float(i) / n, t = float(j) / n;
                    mesh_.push_back({bent(u, t, c, dst), white, {u, t}});
                }
            mesh_dst_ = dst;
            mesh_c_ = c;
        }
        SDL_RenderGeometry(r, big_, mesh_.data(), int(mesh_.size()), mesh_idx_.data(), int(mesh_idx_.size()));
    }

    // Vignette: the picture fades towards the edges.
    if (vig <= 0.0f) return;
    const float edge = dst.w * (0.03f + 0.08f * vig);
    const SDL_FColor dark_c{0, 0, 0, 0.7f * vig}, clear{0, 0, 0, 0};
    auto band = [&](SDL_FPoint a, SDL_FPoint b, SDL_FPoint c2, SDL_FPoint d, SDL_FColor ca, SDL_FColor cb,
                    SDL_FColor cc, SDL_FColor cd) {
        SDL_Vertex q[4] = {{a, ca, {0, 0}}, {b, cb, {0, 0}}, {c2, cc, {0, 0}}, {d, cd, {0, 0}}};
        int id[6] = {0, 1, 2, 0, 2, 3};
        SDL_RenderGeometry(r, nullptr, q, 4, id, 6);
    };
    const float x0 = dst.x, y0 = dst.y, x1 = dst.x + dst.w, y1 = dst.y + dst.h;
    band({x0, y0}, {x1, y0}, {x1, y0 + edge}, {x0, y0 + edge}, dark_c, dark_c, clear, clear);  // top
    band({x0, y1 - edge}, {x1, y1 - edge}, {x1, y1}, {x0, y1}, clear, clear, dark_c, dark_c);  // bottom
    band({x0, y0}, {x0 + edge, y0}, {x0 + edge, y1}, {x0, y1}, dark_c, clear, clear, dark_c);  // left
    band({x1 - edge, y0}, {x1, y0}, {x1, y1}, {x1 - edge, y1}, clear, dark_c, dark_c, clear);  // right
}

bool Crt::draw_around(SDL_Renderer* r, SDL_Texture* spill, const SDL_Rect& box, int margin, int k, const SDL_FRect& dst,
                      float bright, const CrtParams& p) {
    if (!big_ || !mask_ || k <= 0) return false;
    const int gw = w_ + 2 * margin, gh = h_ + 2 * margin; // in game pixels
    if (!around_ || around_margin_ != margin || around_k_ != k) {
        destroy(around_);
        destroy(hide_);
        destroy(around_half_);
        destroy(around_quarter_);
        around_ = make_target(r, gw * factor_, gh * factor_, SDL_SCALEMODE_LINEAR);
        hide_ = make_target(r, gw * k, gh * k, SDL_SCALEMODE_LINEAR, SDL_PIXELFORMAT_ARGB8888);
        around_half_ = make_target(r, gw / 2, gh / 2, SDL_SCALEMODE_LINEAR);
        around_quarter_ = make_target(r, gw / 4, gh / 4, SDL_SCALEMODE_LINEAR);
        around_margin_ = margin;
        around_k_ = k;
    }
    if (!around_ || !hide_ || !around_half_ || !around_quarter_) return false;
    const float scan = level(p.scanlines), mask = level(p.mask), glow = level(p.glow), vig = level(p.vignette);
    const float c = curve_of(level(p.curve)), f = float(factor_) / float(k);
    SDL_Texture* const out = SDL_GetRenderTarget(r);

    const SDL_FRect from{float(box.x), float(box.y), float(box.w), float(box.h)};
    if (glow > 0.0f) {
        const float half = 0.5f / float(k);
        const SDL_FRect to{from.x * half, from.y * half, from.w * half, from.h * half};
        SDL_SetRenderTarget(r, around_half_);
        SDL_SetRenderDrawColor(r, 0, 0, 0, 255);
        SDL_RenderClear(r);
        SDL_RenderTexture(r, spill, &from, &to);
        SDL_SetTextureBlendMode(around_half_, SDL_BLENDMODE_NONE);
        SDL_SetTextureAlphaMod(around_half_, 255);
        SDL_SetRenderTarget(r, around_quarter_);
        SDL_RenderTexture(r, around_half_, nullptr, nullptr);
    }

    // How much it hides, alone: the texture still holds older pictures out of the box.
    SDL_BlendMode mode = SDL_BLENDMODE_NONE;
    SDL_GetTextureBlendMode(spill, &mode);
    SDL_SetTextureBlendMode(spill, SDL_BLENDMODE_NONE);
    SDL_SetRenderTarget(r, hide_);
    SDL_SetRenderDrawColor(r, 0, 0, 0, 0);
    SDL_RenderClear(r);
    SDL_RenderTexture(r, spill, &from, &from);
    SDL_SetTextureBlendMode(spill, mode);

    // Its light, as in draw().
    const SDL_FRect at{from.x * f, from.y * f, from.w * f, from.h * f};
    SDL_SetRenderTarget(r, around_);
    SDL_SetRenderDrawColor(r, 0, 0, 0, 255);
    SDL_RenderClear(r);
    SDL_RenderTexture(r, spill, &from, &at);
    if (scan > 0.0f) {
        const float dark = dark_part(factor_, scan);
        const uint8_t left = uint8_t(255 - int(220.0f * scan));
        std::vector<SDL_FRect> lines;
        const int y0 = std::max(0, int(at.y) / factor_), y1 = std::min(gh, int(at.y + at.h) / factor_ + 1);
        for (int y = y0; y < y1; ++y) lines.push_back({at.x, float((y + 1) * factor_) - dark, at.w, dark});
        SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_MOD);
        SDL_SetRenderDrawColor(r, left, left, left, 255);
        SDL_RenderFillRects(r, lines.data(), int(lines.size()));
        SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    }
    if (mask > 0.0f) {
        const SDL_FRect all{0, 0, float(gw * factor_), float(gh * factor_)}; // the margin is a whole number of stripes
        SDL_RenderTextureTiled(r, mask_, nullptr, 1.0f, &all);
    }
    if (glow > 0.0f) {
        auto add = [&](SDL_Texture* t, float s) {
            const uint8_t v = uint8_t(s * glow);
            SDL_SetTextureBlendMode(t, SDL_BLENDMODE_ADD);
            SDL_SetTextureAlphaMod(t, v);
            SDL_RenderTexture(r, t, nullptr, nullptr);
            SDL_SetTextureBlendMode(t, SDL_BLENDMODE_NONE);
        };
        add(around_half_, 150.0f);
        add(around_quarter_, 180.0f);
    }
    SDL_SetRenderTarget(r, out);

    // Four bands round the picture, bent as it is; as dark as its edge.
    const float shade = bright * (1.0f - 0.7f * vig), mu = float(margin) / float(w_), mv = float(margin) / float(h_);
    std::vector<SDL_Vertex> v;
    std::vector<int> id;
    auto band = [&](float u0, float v0, float u1, float v1, int nu, int nv) {
        const int first = int(v.size());
        for (int j = 0; j <= nv; ++j)
            for (int i = 0; i <= nu; ++i) {
                const float u = u0 + (u1 - u0) * float(i) / float(nu), t = v0 + (v1 - v0) * float(j) / float(nv);
                v.push_back({bent(u, t, c, dst), {0, 0, 0, 1}, {(u + mu) / (1 + 2 * mu), (t + mv) / (1 + 2 * mv)}});
                if (i == nu || j == nv) continue;
                const int a = first + j * (nu + 1) + i, d = a + nu + 1;
                for (int q : {a, a + 1, d + 1, a, d + 1, d}) id.push_back(q);
            }
    };
    constexpr int n = 32, few = 8; // along the picture's sides, the points of draw()'s mesh
    band(-mu, 0, 0, 1, few, n);
    band(1, 0, 1 + mu, 1, few, n);
    band(0, -mv, 1, 0, n, few);
    band(0, 1, 1, 1 + mv, n, few);
    for (float u : {-mu, 1.0f})
        for (float t : {-mv, 1.0f}) band(u, t, u + mu, t + mv, few, few);
    // It hides, then adds its light: the software renderer has no triangles
    // for both at once (premultiplied).
    SDL_SetTextureBlendMode(hide_, SDL_BLENDMODE_BLEND);
    SDL_RenderGeometry(r, hide_, v.data(), int(v.size()), id.data(), int(id.size()));
    for (SDL_Vertex& q : v) q.color = {shade, shade, shade, 1};
    SDL_SetTextureBlendMode(around_, SDL_BLENDMODE_ADD);
    SDL_RenderGeometry(r, around_, v.data(), int(v.size()), id.data(), int(id.size()));
    return true;
}

} // namespace ae
