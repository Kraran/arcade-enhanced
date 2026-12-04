#include "crt.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace ae {

namespace {

SDL_Texture* make_target(SDL_Renderer* r, int w, int h, SDL_ScaleMode mode) {
    SDL_Texture* t = SDL_CreateTexture(r, SDL_PIXELFORMAT_XRGB8888, SDL_TEXTUREACCESS_TARGET, w, h);
    if (t) SDL_SetTextureScaleMode(t, mode);
    return t;
}

void destroy(SDL_Texture*& t) {
    if (t) SDL_DestroyTexture(t);
    t = nullptr;
}

} // namespace

void Crt::release() {
    destroy(big_);
    destroy(half_);
    destroy(quarter_);
    destroy(mask_);
    destroy(mask_light_);
    factor_ = w_ = h_ = 0;
}

bool Crt::ensure(SDL_Renderer* r, int game_w, int game_h, int factor) {
    if (big_ && factor == factor_ && game_w == w_ && game_h == h_) return true;
    release();
    factor_ = factor;
    w_ = game_w;
    h_ = game_h;
    big_ = make_target(r, game_w * factor, game_h * factor, SDL_SCALEMODE_LINEAR);
    half_ = make_target(r, game_w / 2, game_h / 2, SDL_SCALEMODE_LINEAR);
    quarter_ = make_target(r, game_w / 4, game_h / 4, SDL_SCALEMODE_LINEAR);
    auto stripes = [&](uint8_t lo) {
        SDL_Texture* t = SDL_CreateTexture(r, SDL_PIXELFORMAT_XRGB8888, SDL_TEXTUREACCESS_STATIC, 3, 1);
        if (!t) return t;
        const uint32_t l = lo, px[3] = {0xFFFF0000u | (l << 8) | l, 0xFF00FF00u | (l << 16) | l,
                                        0xFF0000FFu | (l << 16) | (l << 8)};
        SDL_UpdateTexture(t, nullptr, px, sizeof px);
        SDL_SetTextureScaleMode(t, SDL_SCALEMODE_NEAREST);
        SDL_SetTextureBlendMode(t, SDL_BLENDMODE_MOD);
        return t;
    };
    mask_ = stripes(0x70);
    mask_light_ = stripes(0xB8);
    return big_ && half_ && quarter_ && mask_ && mask_light_;
}

void Crt::draw(SDL_Renderer* r, SDL_Texture* game, int game_w, int game_h, const SDL_FRect& dst, Level level,
               bool curved) {
    const int factor = std::clamp(int(std::ceil(dst.h / float(game_h))), 3, 8);
    if (!ensure(r, game_w, game_h, factor)) {
        SDL_RenderTexture(r, game, nullptr, &dst);
        return;
    }
    const bool strong = level == Strong;
    const int bw = game_w * factor, bh = game_h * factor;

    // Glow source: the frame blurred by two linear downscales.
    SDL_SetRenderTarget(r, half_);
    SDL_RenderTexture(r, game, nullptr, nullptr);
    SDL_SetRenderTarget(r, quarter_);
    SDL_RenderTexture(r, half_, nullptr, nullptr);

    // Sharp copy of the frame.
    SDL_SetRenderTarget(r, big_);
    SDL_SetTextureBlendMode(game, SDL_BLENDMODE_NONE);
    SDL_RenderTexture(r, game, nullptr, nullptr);

    // Scanlines: the lower part of every game line is darkened.
    const float dark = std::max(1.0f, std::round(float(factor) * (strong ? 0.45f : 0.34f)));
    std::vector<SDL_FRect> lines(static_cast<size_t>(game_h));
    for (int y = 0; y < game_h; ++y) lines[size_t(y)] = {0, float((y + 1) * factor) - dark, float(bw), dark};
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(r, 0, 0, 0, strong ? 190 : 120);
    SDL_RenderFillRects(r, lines.data(), int(lines.size()));

    // Phosphor mask: aperture-grille stripes, one column each.
    SDL_Texture* mask = strong ? mask_ : mask_light_;
    SDL_FRect all{0, 0, float(bw), float(bh)};
    SDL_RenderTextureTiled(r, mask, nullptr, 1.0f, &all);

    // Glow, added back on top: it also makes up for the light lost to the
    // scanlines and the mask.
    SDL_SetTextureBlendMode(half_, SDL_BLENDMODE_ADD);
    SDL_SetTextureAlphaMod(half_, strong ? 120 : 90);
    SDL_RenderTexture(r, half_, nullptr, nullptr);
    SDL_SetTextureBlendMode(quarter_, SDL_BLENDMODE_ADD);
    SDL_SetTextureAlphaMod(quarter_, strong ? 140 : 100);
    SDL_RenderTexture(r, quarter_, nullptr, nullptr);
    SDL_SetTextureBlendMode(half_, SDL_BLENDMODE_NONE);
    SDL_SetTextureBlendMode(quarter_, SDL_BLENDMODE_NONE);
    SDL_SetTextureBlendMode(game, SDL_BLENDMODE_BLEND);

    SDL_SetRenderTarget(r, nullptr);

    if (!curved) {
        SDL_RenderTexture(r, big_, nullptr, &dst);
    } else {
        // Curved screen: a grid whose corners are pulled inwards.
        const int n = 32;
        const float c = strong ? 0.055f : 0.035f;
        std::vector<SDL_Vertex> v;
        v.reserve(size_t((n + 1) * (n + 1)));
        const SDL_FColor white{1, 1, 1, 1};
        for (int j = 0; j <= n; ++j)
            for (int i = 0; i <= n; ++i) {
                float u = float(i) / n, t = float(j) / n;
                float x = u * 2 - 1, y = t * 2 - 1;
                float px = x * (1 - c * y * y), py = y * (1 - c * x * x);
                v.push_back({{dst.x + (px + 1) * 0.5f * dst.w, dst.y + (py + 1) * 0.5f * dst.h}, white, {u, t}});
            }
        std::vector<int> idx;
        idx.reserve(size_t(n * n * 6));
        for (int j = 0; j < n; ++j)
            for (int i = 0; i < n; ++i) {
                int a = j * (n + 1) + i, b = a + 1, d = a + (n + 1), e = d + 1;
                int q[6] = {a, b, e, a, e, d};
                idx.insert(idx.end(), q, q + 6);
            }
        SDL_RenderGeometry(r, big_, v.data(), int(v.size()), idx.data(), int(idx.size()));
    }

    // Vignette: the picture fades slightly towards the edges.
    const float edge = dst.w * (strong ? 0.09f : 0.06f);
    const SDL_FColor dark_c{0, 0, 0, strong ? 0.55f : 0.35f}, clear{0, 0, 0, 0};
    auto band = [&](SDL_FPoint a, SDL_FPoint b, SDL_FPoint c2, SDL_FPoint d, bool outer_ab) {
        SDL_Vertex q[4] = {{a, outer_ab ? dark_c : clear, {0, 0}}, {b, outer_ab ? dark_c : clear, {0, 0}},
                           {c2, outer_ab ? clear : dark_c, {0, 0}}, {d, outer_ab ? clear : dark_c, {0, 0}}};
        int id[6] = {0, 1, 2, 0, 2, 3};
        SDL_RenderGeometry(r, nullptr, q, 4, id, 6);
    };
    const float x0 = dst.x, y0 = dst.y, x1 = dst.x + dst.w, y1 = dst.y + dst.h;
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    band({x0, y0}, {x1, y0}, {x1, y0 + edge}, {x0, y0 + edge}, true);  // top
    band({x0, y1 - edge}, {x1, y1 - edge}, {x1, y1}, {x0, y1}, false); // bottom
    band({x0, y0}, {x0 + edge, y0}, {x0 + edge, y1}, {x0, y1}, true);  // left: outer side is a, d
    band({x1 - edge, y0}, {x1, y0}, {x1, y1}, {x1 - edge, y1}, false); // right
}

} // namespace ae
