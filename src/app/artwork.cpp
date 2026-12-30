#include "artwork.h"

#include <algorithm>
#include <cmath>

namespace ae {

namespace {

SDL_Surface* decode_png(const std::vector<uint8_t>& data) {
    if (data.empty()) return nullptr;
    SDL_IOStream* io = SDL_IOFromConstMem(data.data(), data.size());
    if (!io) return nullptr;
    SDL_Surface* s = SDL_LoadPNG_IO(io, true);
    if (!s) return nullptr;
    SDL_Surface* c = SDL_ConvertSurface(s, SDL_PIXELFORMAT_RGBA32);
    SDL_DestroySurface(s);
    return c;
}

SDL_BlendMode blend_of(layout::Blend b) {
    switch (b) {
    case layout::Blend::Add: return SDL_BLENDMODE_ADD;
    case layout::Blend::Multiply: return SDL_BLENDMODE_MUL;
    default: return SDL_BLENDMODE_BLEND;
    }
}

// Where a part of an element lands, in view units.
layout::Rect part_rect(const layout::Item& it, const layout::Element& e, const layout::Component& part) {
    const layout::Rect& ex = e.extent;
    if (!part.has_bounds || ex.w <= 0 || ex.h <= 0) return it.bounds;
    float fx = (part.bounds.x - ex.x) / ex.w, fy = (part.bounds.y - ex.y) / ex.h;
    float fw = part.bounds.w / ex.w, fh = part.bounds.h / ex.h;
    // The part's place once the element is turned (clockwise).
    if (it.rotate == 180) {
        fx = 1 - fx - fw;
        fy = 1 - fy - fh;
    } else if (it.rotate == 90) {
        const float x = fx, w = fw;
        fx = 1 - fy - fh;
        fy = x;
        fw = fh;
        fh = w;
    } else if (it.rotate == 270) {
        const float x = fx, w = fw;
        fx = fy;
        fy = 1 - x - w;
        fw = fh;
        fh = w;
    }
    const layout::Rect& b = it.bounds;
    return {b.x + fx * b.w, b.y + fy * b.h, fw * b.w, fh * b.h};
}

bool same_rect(const layout::Rect& a, const layout::Rect& b) {
    const float eps = std::max(a.w, a.h) * 0.002f;
    return std::fabs(a.x - b.x) <= eps && std::fabs(a.y - b.y) <= eps && std::fabs(a.w - b.w) <= eps &&
           std::fabs(a.h - b.h) <= eps;
}

} // namespace

bool Artwork::open(const std::string& path, std::string& error) {
    close();
    if (!files_.open(path)) {
        error = "no .lay file";
        return false;
    }
    std::string text;
    if (!files_.layout_text(text)) {
        error = "unreadable .lay file";
        return false;
    }
    if (!layout::parse(text, lay_, error)) {
        lay_ = {};
        return false;
    }
    return true;
}

std::vector<std::string> Artwork::view_names() const {
    std::vector<std::string> v;
    for (const auto& view : lay_.views) v.push_back(view.name);
    return v;
}

void Artwork::release() {
    for (auto& [k, t] : textures_)
        if (t) SDL_DestroyTexture(t);
    textures_.clear();
    failed_.clear();
    for (SDL_Texture** t : {&sides_, &blur1_, &blur2_})
        if (*t) {
            SDL_DestroyTexture(*t);
            *t = nullptr;
        }
    sides_key_.clear();
}

layout::Rect Artwork::opening(const layout::View& v, const Options& o) {
    std::string key = v.name + "#" + std::to_string(o.port & 0xFF);
    for (const auto& h : o.hidden) key += "|" + h;
    if (auto it = openings_.find(key); it != openings_.end()) return it->second;
    const layout::Rect scr = v.screen;
    layout::Rect result = scr;
    if (scr.w <= 0 || scr.h <= 0) return result;

    // Coverage of a grid over the screen by the opaque images drawn after it.
    const int n = 160;
    std::vector<uint8_t> covered(size_t(n) * n, 0);
    bool after = false;
    for (const auto& it : v.items) {
        if (it.screen) {
            after = true;
            continue;
        }
        if (!after || it.blend != layout::Blend::Alpha || it.color.a < 0.5f) continue;
        if (!it.collection.empty() && std::find(o.hidden.begin(), o.hidden.end(), it.collection) != o.hidden.end())
            continue;
        const layout::Element* e = lay_.element(it.element);
        if (!e) continue;
        const int state = layout::item_state(it, *e, o.port, o.output);
        for (const auto& part : e->parts) {
            if (part.state >= 0 && part.state != state) continue;
            if (part.kind == layout::Component::Box) continue;
            const layout::Rect pr = part_rect(it, *e, part);
            if (pr.x >= scr.right() || pr.right() <= scr.x || pr.y >= scr.bottom() || pr.bottom() <= scr.y) continue;
            SDL_Surface* sf = surface(part);
            if (!sf) continue;
            for (int gy = 0; gy < n; ++gy)
                for (int gx = 0; gx < n; ++gx) {
                    const float px = scr.x + (float(gx) + 0.5f) * scr.w / float(n);
                    const float py = scr.y + (float(gy) + 0.5f) * scr.h / float(n);
                    float u = (px - pr.x) / pr.w, w = (py - pr.y) / pr.h;
                    if (u < 0 || u >= 1 || w < 0 || w >= 1) continue;
                    // Back to the picture's own axes (turned clockwise on screen).
                    if (it.rotate == 180) {
                        u = 1 - u;
                        w = 1 - w;
                    } else if (it.rotate == 90) {
                        const float pu = u;
                        u = w;
                        w = 1 - pu;
                    } else if (it.rotate == 270) {
                        const float pu = u;
                        u = 1 - w;
                        w = pu;
                    }
                    const int ix = std::min(sf->w - 1, int(u * float(sf->w)));
                    const int iy = std::min(sf->h - 1, int(w * float(sf->h)));
                    const uint8_t a =
                        static_cast<const uint8_t*>(sf->pixels)[size_t(iy) * size_t(sf->pitch) + size_t(ix) * 4 + 3];
                    if (a >= 128) covered[size_t(gy) * n + size_t(gx)] = 1;
                }
            SDL_DestroySurface(sf);
        }
    }
    // Trim the rows, then the columns, that are mostly hidden.
    auto row_hidden = [&](int y, int x0, int x1) {
        int c = 0;
        for (int x = x0; x < x1; ++x) c += covered[size_t(y) * n + size_t(x)];
        return c * 2 > x1 - x0;
    };
    auto col_hidden = [&](int x, int y0, int y1) {
        int c = 0;
        for (int y = y0; y < y1; ++y) c += covered[size_t(y) * n + size_t(x)];
        return c * 2 > y1 - y0;
    };
    int top = 0, bottom = n, left = 0, right = n;
    while (top < bottom && row_hidden(top, 0, n)) ++top;
    while (bottom > top && row_hidden(bottom - 1, 0, n)) --bottom;
    while (left < right && col_hidden(left, top, bottom)) ++left;
    while (right > left && col_hidden(right - 1, top, bottom)) --right;
    if (bottom - top >= n / 4 && right - left >= n / 4) {
        const float cw = scr.w / float(n), ch = scr.h / float(n);
        result = {scr.x + float(left) * cw, scr.y + float(top) * ch, float(right - left) * cw,
                  float(bottom - top) * ch};
    }
    openings_[key] = result;
    return result;
}

void Artwork::close() {
    release();
    openings_.clear();
    lay_ = {};
    files_ = {};
}

SDL_Surface* Artwork::surface(const layout::Component& c) {
    std::vector<uint8_t> data;
    files_.read(c.file, data);
    SDL_Surface* s = decode_png(data);
    if (!s) {
        SDL_Log("artwork: cannot read %s", c.file.c_str());
        return nullptr;
    }
    if (!c.alphafile.empty()) {
        // The mask's brightness becomes the image's alpha.
        files_.read(c.alphafile, data);
        SDL_Surface* m = decode_png(data);
        if (m && (m->w != s->w || m->h != s->h)) {
            SDL_Surface* sc = SDL_ScaleSurface(m, s->w, s->h, SDL_SCALEMODE_LINEAR);
            SDL_DestroySurface(m);
            m = sc;
        }
        if (m) {
            for (int y = 0; y < s->h; ++y) {
                uint8_t* d = static_cast<uint8_t*>(s->pixels) + size_t(y) * size_t(s->pitch);
                const uint8_t* a = static_cast<const uint8_t*>(m->pixels) + size_t(y) * size_t(m->pitch);
                for (int x = 0; x < s->w; ++x) {
                    const uint8_t* mp = a + size_t(x) * 4;
                    uint32_t lum = (uint32_t(mp[0]) + mp[1] + mp[2]) / 3;
                    d[size_t(x) * 4 + 3] = uint8_t(uint32_t(d[size_t(x) * 4 + 3]) * lum * mp[3] / (255u * 255u));
                }
            }
            SDL_DestroySurface(m);
        }
    }
    return s;
}

SDL_Texture* Artwork::texture(SDL_Renderer* r, const layout::Component& c) {
    const std::string key = c.file + "|" + c.alphafile;
    if (auto it = textures_.find(key); it != textures_.end()) return it->second;
    if (failed_.count(key)) return nullptr;
    SDL_Surface* s = surface(c);
    if (!s) {
        failed_[key] = true;
        return nullptr;
    }
    // Large scans are reduced to what the GPU accepts (and to 4096 pixels).
    int max = int(SDL_GetNumberProperty(SDL_GetRendererProperties(r), SDL_PROP_RENDERER_MAX_TEXTURE_SIZE_NUMBER, 4096));
    max = std::min(max > 0 ? max : 4096, 4096);
    if (s->w > max || s->h > max) {
        float k = float(max) / float(std::max(s->w, s->h));
        SDL_Surface* sc = SDL_ScaleSurface(s, std::max(1, int(float(s->w) * k)), std::max(1, int(float(s->h) * k)),
                                           SDL_SCALEMODE_LINEAR);
        SDL_DestroySurface(s);
        s = sc;
        if (!s) {
            failed_[key] = true;
            return nullptr;
        }
    }
    SDL_Texture* t = SDL_CreateTextureFromSurface(r, s);
    SDL_DestroySurface(s);
    if (!t) {
        failed_[key] = true;
        return nullptr;
    }
    SDL_SetTextureScaleMode(t, SDL_SCALEMODE_LINEAR);
    textures_[key] = t;
    return t;
}

std::array<float, 3> Artwork::screen_tint(const Options& o) const {
    std::array<float, 3> t{1.0f, 1.0f, 1.0f};
    const layout::View* v = lay_.view(o.view);
    if (!v || !v->has_screen) return t;
    const float cx = v->screen.x + v->screen.w / 2, cy = v->screen.y + v->screen.h / 2;
    for (const layout::Item& it : v->items) {
        if (it.screen || it.blend != layout::Blend::Multiply) continue;
        if (!it.collection.empty() && std::find(o.hidden.begin(), o.hidden.end(), it.collection) != o.hidden.end()) continue;
        if (cx < it.bounds.x || cx > it.bounds.right() || cy < it.bounds.y || cy > it.bounds.bottom()) continue;
        const layout::Element* e = lay_.element(it.element);
        if (!e) continue;
        const int state = layout::item_state(it, *e, o.port, o.output);
        for (const auto& part : e->parts) {
            if (part.state >= 0 && part.state != state) continue;
            if (part.kind != layout::Component::Box) continue; // a picture: no single colour
            t[0] *= part.color.r * it.color.r;
            t[1] *= part.color.g * it.color.g;
            t[2] *= part.color.b * it.color.b;
        }
    }
    return t;
}

bool Artwork::draw(SDL_Renderer* r, const SDL_FRect& region, const Options& o,
                   const std::function<void(const SDL_FRect&)>& screen) {
    SDL_FRect drawn{};
    if (!draw_view(r, region, o, &screen, &drawn)) return false;
    if (o.fill_sides > 0) fill_sides(r, region, o, drawn);
    return true;
}

// Empty space left and right of the art is filled with its outer edges,
// mirrored back and forth, so a wide
// window shows a continuous cabinet. Done on the fly from the user's own
// artwork; nothing is saved. A gradient darkens them towards the window edge.
void Artwork::fill_sides(SDL_Renderer* r, const SDL_FRect& region, const Options& o, const SDL_FRect& drawn) {
    const float left = drawn.x - region.x, right = region.x + region.w - (drawn.x + drawn.w);
    if ((left < 2 && right < 2) || drawn.w < 32 || drawn.h < 32) return;
    // The texture holds the art exactly as on screen (same coordinates). It is
    // only rebuilt when the size, view or collections change.
    const int tw = int(std::ceil(region.x + region.w)), th = int(std::ceil(region.y + region.h));
    std::string key = o.view + "|" + std::to_string(int(std::lround(region.x))) + "," +
                      std::to_string(int(std::lround(region.y))) + "," + std::to_string(tw) + "x" + std::to_string(th) +
                      "|" + std::to_string(o.zoom) + "|" + std::to_string(o.margin) + "|" +
                      std::to_string(o.screen_size) + "|" + std::to_string(o.port & 0xFF);
    for (const auto& h : o.hidden) key += "|" + h;
    if (!sides_ || key != sides_key_) {
        // The big texture is kept while it is large enough (the region changes
        // every frame while the menu slides in or out): only its content is redone.
        float sw = 0, sh = 0;
        if (sides_) SDL_GetTextureSize(sides_, &sw, &sh);
        if (sides_ && (int(sw) < tw || int(sh) < th)) {
            SDL_DestroyTexture(sides_);
            sides_ = nullptr;
        }
        for (SDL_Texture** t : {&blur1_, &blur2_})
            if (*t) {
                SDL_DestroyTexture(*t);
                *t = nullptr;
            }
        sides_key_ = key;
        if (!sides_) {
            int ow = 0, oh = 0;
            SDL_GetCurrentRenderOutputSize(r, &ow, &oh);
            sides_ = SDL_CreateTexture(r, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_TARGET, std::max(tw, ow),
                                       std::max(th, oh));
        }
        if (!sides_) return;
        SDL_Texture* old = SDL_GetRenderTarget(r);
        SDL_SetRenderTarget(r, sides_);
        SDL_SetRenderDrawColor(r, 0, 0, 0, 255);
        SDL_RenderClear(r);
        draw_view(r, region, o, nullptr, nullptr);
        SDL_SetTextureBlendMode(sides_, SDL_BLENDMODE_NONE);
        SDL_SetTextureScaleMode(sides_, SDL_SCALEMODE_LINEAR);
        // Soft copies of the outer edges for the blurred mode: each edge
        // strip is reduced in two steps to a few texels, then stretched.
        const float strip = std::floor(drawn.w * 0.12f);
        const int mid_w = 16, mid_h = std::max(8, int(drawn.h / 4));
        const int end_w = 4, end_h = std::max(4, int(drawn.h / 24));
        SDL_Texture* mid = SDL_CreateTexture(r, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_TARGET, mid_w, mid_h);
        if (mid) {
            SDL_SetTextureScaleMode(mid, SDL_SCALEMODE_LINEAR);
            SDL_SetTextureBlendMode(mid, SDL_BLENDMODE_NONE);
            for (int side = 0; side < 2; ++side) {
                SDL_Texture*& out = side == 0 ? blur1_ : blur2_;
                out = SDL_CreateTexture(r, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_TARGET, end_w, end_h);
                if (!out) continue;
                SDL_SetTextureScaleMode(out, SDL_SCALEMODE_LINEAR);
                SDL_SetTextureBlendMode(out, SDL_BLENDMODE_NONE);
                const float sx = side == 0 ? drawn.x + 1 : drawn.x + drawn.w - strip - 1;
                const SDL_FRect src{sx, drawn.y + 1, strip, drawn.h - 2};
                SDL_SetRenderTarget(r, mid);
                SDL_RenderTexture(r, sides_, &src, nullptr);
                SDL_SetRenderTarget(r, out);
                SDL_RenderTexture(r, mid, nullptr, nullptr);
            }
            SDL_DestroyTexture(mid);
        }
        SDL_SetRenderTarget(r, old);
    }
    SDL_Rect clip{int(region.x), int(region.y), int(std::ceil(region.w)), int(std::ceil(region.h))};
    SDL_SetRenderClipRect(r, &clip);
    auto shade = [&](float x0, float x1, bool dark_left, float amount) {
        const float al = dark_left ? amount : 0.0f, ar = dark_left ? 0.0f : amount;
        const float y0 = region.y, y1 = region.y + region.h;
        SDL_Vertex vx[4] = {{{x0, y0}, {0, 0, 0, al}, {0, 0}},
                            {{x1, y0}, {0, 0, 0, ar}, {0, 0}},
                            {{x1, y1}, {0, 0, 0, ar}, {0, 0}},
                            {{x0, y1}, {0, 0, 0, al}, {0, 0}}};
        const int idx[6] = {0, 1, 2, 0, 2, 3};
        SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
        SDL_RenderGeometry(r, nullptr, vx, 4, idx, 6);
    };
    if (o.fill_sides == 1 && blur1_ && blur2_) {
        // Blurred: the colours of the bezel edge, softened and stretched to
        // the window edge, mirrored so they meet the art without a step.
        if (left >= 2) {
            SDL_SetTextureColorModFloat(blur1_, 0.8f, 0.8f, 0.8f);
            const SDL_FRect dst{region.x, drawn.y, left, drawn.h};
            SDL_RenderTextureRotated(r, blur1_, nullptr, &dst, 0.0, nullptr, SDL_FLIP_HORIZONTAL);
            shade(region.x, drawn.x, true, 0.6f);
        }
        if (right >= 2) {
            SDL_SetTextureColorModFloat(blur2_, 0.8f, 0.8f, 0.8f);
            const SDL_FRect dst{drawn.x + drawn.w, drawn.y, right, drawn.h};
            SDL_RenderTextureRotated(r, blur2_, nullptr, &dst, 0.0, nullptr, SDL_FLIP_HORIZONTAL);
            shade(drawn.x + drawn.w, region.x + region.w, false, 0.6f);
        }
    } else if (o.fill_sides == 2) {
        // Mirrored: the outer tenth of the art (the bezel edge), back and forth.
        const float strip = std::max(4.0f, std::floor(drawn.w * 0.1f));
        auto run = [&](bool to_left, float gap) {
            const float edge = to_left ? drawn.x : drawn.x + drawn.w;
            // One texel in from each side, so filtering never picks up the black around the art.
            const float sx = (to_left ? drawn.x : drawn.x + drawn.w - strip) + 1;
            const SDL_FRect src{sx, drawn.y + 1, strip - 2, drawn.h - 2};
            for (int i = 0; float(i) * strip < gap; ++i) {
                const float done = float(i) * strip;
                const float x = to_left ? edge - done - strip : edge + done;
                const SDL_FRect dst{x, drawn.y, strip, drawn.h};
                // Even steps are mirror images, odd steps the strip as it is.
                const SDL_FlipMode flip = (i % 2 == 0) ? SDL_FLIP_HORIZONTAL : SDL_FLIP_NONE;
                SDL_RenderTextureRotated(r, sides_, &src, &dst, 0.0, nullptr, flip);
            }
            shade(to_left ? region.x : edge, to_left ? edge : region.x + region.w, to_left, 0.55f);
        };
        if (left >= 2) run(true, left);
        if (right >= 2) run(false, right);
    }
    SDL_SetRenderClipRect(r, nullptr);
}

bool Artwork::draw_view(SDL_Renderer* r, const SDL_FRect& region, const Options& o,
                        const std::function<void(const SDL_FRect&)>* screen, SDL_FRect* drawn) {
    const layout::View* v = lay_.view(o.view);
    if (!v) return false;
    auto hidden = [&](const layout::Item& it) {
        return !it.collection.empty() && std::find(o.hidden.begin(), o.hidden.end(), it.collection) != o.hidden.end();
    };
    // The game goes into the visible part of the screen (what the bezel
    // leaves open), centred and reduced to o.screen_size of it.
    const layout::Rect open = opening(*v, o);
    const float sz = std::clamp(o.screen_size, 0.3f, 1.0f);
    const layout::Rect game{open.x + open.w * (1 - sz) / 2, open.y + open.h * (1 - sz) / 2, open.w * sz,
                            open.h * sz};
    // View units to pixels: the whole visible view, the screen opening, or
    // the game itself (only a little art above and below it).
    layout::Rect src = o.zoom >= 2 ? game : o.zoom == 1 ? open : layout::extent(*v, o.hidden);
    if (o.zoom > 0 && o.margin > 0.0f) {
        const float m = src.h * o.margin;
        src = {src.x, src.y - m, src.w, src.h + 2 * m};
    }
    if (src.w <= 0 || src.h <= 0) return false;
    const float k = std::min(region.w / src.w, region.h / src.h);
    const float ox = region.x + (region.w - src.w * k) / 2 - src.x * k;
    const float oy = region.y + (region.h - src.h * k) / 2 - src.y * k;
    placing_ = {{ox, oy}, k};
    auto map = [&](const layout::Rect& b) {
        return SDL_FRect{std::round(ox + b.x * k), std::round(oy + b.y * k), std::round(b.w * k), std::round(b.h * k)};
    };
    // Elements laid exactly over the screen (colour overlays) follow the game.
    auto place = [&](const layout::Rect& b) { return same_rect(b, v->screen) ? game : b; };
    if (drawn) {
        // Where the art actually is on screen, within the region.
        const SDL_FRect all = map(layout::extent(*v, o.hidden));
        const float x0 = std::max(all.x, region.x), x1 = std::min(all.x + all.w, region.x + region.w);
        const float y0 = std::max(all.y, region.y), y1 = std::min(all.y + all.h, region.y + region.h);
        *drawn = {x0, y0, std::max(0.0f, x1 - x0), std::max(0.0f, y1 - y0)};
    }
    SDL_Rect clip{int(region.x), int(region.y), int(std::ceil(region.w)), int(std::ceil(region.h))};
    SDL_SetRenderClipRect(r, &clip);
    for (const auto& it : v->items) {
        if (hidden(it)) continue;
        if (it.screen) {
            if (screen) (*screen)(map(game));
            SDL_SetRenderClipRect(r, &clip); // the game drawing may change it
            continue;
        }
        const layout::Element* e = lay_.element(it.element);
        if (!e) continue;
        const int state = layout::item_state(it, *e, o.port, o.output);
        layout::Item placed = it;
        placed.bounds = place(it.bounds);
        for (const auto& part : e->parts) {
            if (part.state >= 0 && part.state != state) continue;
            const SDL_FRect pd = map(part_rect(placed, *e, part));
            const float cr = part.color.r * it.color.r, cg = part.color.g * it.color.g, cb = part.color.b * it.color.b,
                        ca = part.color.a * it.color.a;
            if (ca <= 0.0f && it.blend != layout::Blend::Multiply) continue;
            if (part.kind == layout::Component::Box) {
                SDL_SetRenderDrawBlendMode(r, blend_of(it.blend));
                SDL_SetRenderDrawColorFloat(r, cr, cg, cb, it.blend == layout::Blend::Multiply ? 1.0f : ca);
                SDL_RenderFillRect(r, &pd);
                continue;
            }
            SDL_Texture* t = texture(r, part);
            if (!t) continue;
            SDL_SetTextureBlendMode(t, blend_of(it.blend));
            const float dim = screen && (it.collection.empty() || it.collection != o.undimmed) ? o.dim : 1.0f; // without the game: the picture kept for the sides
            SDL_SetTextureColorModFloat(t, cr * dim, cg * dim, cb * dim);
            SDL_SetTextureAlphaModFloat(t, ca);
            if (it.rotate == 0) {
                SDL_RenderTexture(r, t, nullptr, &pd);
                // Moved: over itself, so that nothing opens at its edges.
                if (screen && (o.shift.x != 0.0f || o.shift.y != 0.0f)) {
                    const layout::Rect b = part_rect(placed, *e, part);
                    const SDL_FRect moved = map({b.x + o.shift.x, b.y + o.shift.y, b.w, b.h});
                    SDL_RenderTexture(r, t, nullptr, &moved);
                }
            } else if (it.rotate == 180) {
                SDL_RenderTextureRotated(r, t, nullptr, &pd, 180.0, nullptr, SDL_FLIP_NONE);
            } else {
                // A quarter turn: drawn at its own size, turned about the centre.
                const SDL_FRect own{pd.x + (pd.w - pd.h) / 2, pd.y + (pd.h - pd.w) / 2, pd.h, pd.w};
                SDL_RenderTextureRotated(r, t, nullptr, &own, double(it.rotate), nullptr, SDL_FLIP_NONE);
            }
        }
    }
    SDL_SetRenderClipRect(r, nullptr);
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    return true;
}

void Artwork::each_picture(SDL_Renderer* r, const SDL_FRect& region, const Options& o, const layout::Rect& part,
                           const std::function<void(SDL_Texture*, const SDL_FRect&, const SDL_FRect&)>& draw) {
    const layout::View* v = lay_.view(o.view);
    if (!v) return;
    const SDL_Rect clip{int(region.x), int(region.y), int(std::ceil(region.w)), int(std::ceil(region.h))};
    SDL_SetRenderClipRect(r, &clip);
    const float k = placing_.scale;
    for (const auto& it : v->items) {
        const layout::Rect& b = it.bounds;
        if (it.screen || it.rotate != 0 || it.blend != layout::Blend::Alpha) continue;
        if (part.x < b.x || part.y < b.y || part.right() > b.right() || part.bottom() > b.bottom()) continue;
        if (!it.collection.empty() && std::find(o.hidden.begin(), o.hidden.end(), it.collection) != o.hidden.end()) continue;
        const layout::Element* e = lay_.element(it.element);
        if (!e || e->parts.size() != 1 || e->parts[0].kind != layout::Component::Image) continue;
        SDL_Texture* t = texture(r, e->parts[0]);
        if (!t) continue;
        // Placed as draw_view() does, to the pixel.
        const SDL_FRect all{std::round(placing_.origin.x + b.x * k), std::round(placing_.origin.y + b.y * k), std::round(b.w * k), std::round(b.h * k)};
        const float x = (part.x - b.x) / b.w, y = (part.y - b.y) / b.h, w = part.w / b.w, h = part.h / b.h;
        SDL_SetTextureBlendMode(t, SDL_BLENDMODE_ADD);
        SDL_SetTextureAlphaModFloat(t, 1.0f);
        draw(t, {x, y, w, h}, {all.x + x * all.w, all.y + y * all.h, w * all.w, h * all.h});
    }
    SDL_SetRenderClipRect(r, nullptr);
}

void Artwork::light(SDL_Renderer* r, const SDL_FRect& region, const Options& o, const layout::Rect& part, float amount,
                    const std::array<float, 3>& color) {
    if (amount <= 0.0f) return;
    each_picture(r, region, o, part, [&](SDL_Texture* t, const SDL_FRect& in, const SDL_FRect& to) {
        const SDL_FRect from{in.x * float(t->w), in.y * float(t->h), in.w * float(t->w), in.h * float(t->h)};
        for (float left = amount; left > 0.0f; left -= 1.0f) {
            const float a = std::min(left, 1.0f);
            SDL_SetTextureColorModFloat(t, a * color[0], a * color[1], a * color[2]);
            SDL_RenderTexture(r, t, &from, &to);
        }
    });
}

void Artwork::light(SDL_Renderer* r, const SDL_FRect& region, const Options& o, const layout::Rect& part, int columns, int rows,
                    const std::function<std::array<float, 3>(float, float)>& color) {
    if (columns < 1 || rows < 1) return;
    std::vector<std::array<float, 3>> lit;
    float most = 0.0f;
    for (int j = 0; j <= rows; ++j)
        for (int i = 0; i <= columns; ++i) {
            lit.push_back(color(part.x + part.w * float(i) / float(columns), part.y + part.h * float(j) / float(rows)));
            for (float v : lit.back()) most = std::max(most, v);
        }
    if (most < 1.0f / 255.0f) return;
    std::vector<int> corners;
    for (int j = 0; j < rows; ++j)
        for (int i = 0; i < columns; ++i) {
            const int a = j * (columns + 1) + i, b = a + 1, c = a + columns + 1, d = c + 1;
            corners.insert(corners.end(), {a, b, c, b, d, c});
        }
    each_picture(r, region, o, part, [&](SDL_Texture* t, const SDL_FRect& in, const SDL_FRect& to) {
        SDL_SetTextureColorModFloat(t, 1.0f, 1.0f, 1.0f);
        std::vector<SDL_Vertex> mesh(lit.size());
        // A colour goes up to 1: what is over it in more passes.
        for (float done = 0.0f; done < most; done += 1.0f) {
            for (size_t n = 0; n < mesh.size(); ++n) {
                const float u = float(n % size_t(columns + 1)) / float(columns), v = float(n / size_t(columns + 1)) / float(rows);
                auto part_of = [&](float c) { return std::clamp(c - done, 0.0f, 1.0f); };
                mesh[n].position = {to.x + u * to.w, to.y + v * to.h};
                mesh[n].tex_coord = {in.x + u * in.w, in.y + v * in.h};
                mesh[n].color = {part_of(lit[n][0]), part_of(lit[n][1]), part_of(lit[n][2]), 1.0f};
            }
            SDL_RenderGeometry(r, t, mesh.data(), int(mesh.size()), corners.data(), int(corners.size()));
        }
    });
}

std::vector<uint32_t> Artwork::tones(SDL_Renderer* r, const SDL_FRect& region, const Options& o, const layout::Rect& part, int columns, int rows) {
    std::vector<uint32_t> out;
    SDL_Texture* small = SDL_CreateTexture(r, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_TARGET, columns, rows);
    if (!small) return out;
    SDL_Texture* old = SDL_GetRenderTarget(r);
    SDL_SetRenderTarget(r, small);
    SDL_SetRenderDrawColor(r, 0, 0, 0, 255);
    SDL_RenderClear(r);
    SDL_SetRenderTarget(r, old);
    each_picture(r, region, o, part, [&](SDL_Texture* t, const SDL_FRect& in, const SDL_FRect&) {
        const SDL_FRect from{in.x * float(t->w), in.y * float(t->h), in.w * float(t->w), in.h * float(t->h)};
        SDL_SetTextureColorModFloat(t, 1.0f, 1.0f, 1.0f);
        SDL_SetRenderTarget(r, small);
        SDL_RenderTexture(r, t, &from, nullptr);
        SDL_SetRenderTarget(r, old);
    });
    SDL_SetRenderTarget(r, small);
    SDL_Surface* raw = SDL_RenderReadPixels(r, nullptr);
    SDL_SetRenderTarget(r, old);
    SDL_DestroyTexture(small);
    SDL_Surface* s = raw ? SDL_ConvertSurface(raw, SDL_PIXELFORMAT_ARGB8888) : nullptr;
    SDL_DestroySurface(raw);
    if (!s) return out;
    if (s->w == columns && s->h == rows)
        for (int y = 0; y < rows; ++y) {
            const auto* line = reinterpret_cast<const uint32_t*>(static_cast<const uint8_t*>(s->pixels) + y * s->pitch);
            for (int x = 0; x < columns; ++x) out.push_back(line[x] & 0xFFFFFF);
        }
    SDL_DestroySurface(s);
    return out;
}

} // namespace ae
