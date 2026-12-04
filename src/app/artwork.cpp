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
}

void Artwork::close() {
    release();
    lay_ = {};
    files_ = {};
}

SDL_Texture* Artwork::texture(SDL_Renderer* r, const layout::Component& c) {
    const std::string key = c.file + "|" + c.alphafile;
    if (auto it = textures_.find(key); it != textures_.end()) return it->second;
    if (failed_.count(key)) return nullptr;
    std::vector<uint8_t> data;
    files_.read(c.file, data);
    SDL_Surface* s = decode_png(data);
    if (!s) {
        SDL_Log("artwork: cannot read %s", c.file.c_str());
        failed_[key] = true;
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

bool Artwork::draw(SDL_Renderer* r, const SDL_FRect& region, const Options& o,
                   const std::function<void(const SDL_FRect&)>& screen) {
    const layout::View* v = lay_.view(o.view);
    if (!v) return false;
    auto hidden = [&](const layout::Item& it) {
        return !it.collection.empty() && std::find(o.hidden.begin(), o.hidden.end(), it.collection) != o.hidden.end();
    };
    // View units to pixels: the whole visible view, or the screen area.
    layout::Rect src = o.zoom ? v->screen : layout::extent(*v, o.hidden);
    if (o.zoom && o.margin > 0.0f) {
        const float m = std::max(src.w, src.h) * o.margin;
        src = {src.x - m, src.y - m, src.w + 2 * m, src.h + 2 * m};
    }
    if (src.w <= 0 || src.h <= 0) return false;
    const float k = std::min(region.w / src.w, region.h / src.h);
    const float ox = region.x + (region.w - src.w * k) / 2 - src.x * k;
    const float oy = region.y + (region.h - src.h * k) / 2 - src.y * k;
    auto map = [&](const layout::Rect& b) {
        return SDL_FRect{std::round(ox + b.x * k), std::round(oy + b.y * k), std::round(b.w * k), std::round(b.h * k)};
    };
    SDL_Rect clip{int(region.x), int(region.y), int(std::ceil(region.w)), int(std::ceil(region.h))};
    SDL_SetRenderClipRect(r, &clip);
    for (const auto& it : v->items) {
        if (hidden(it)) continue;
        const SDL_FRect dst = map(it.bounds);
        if (it.screen) {
            screen(dst);
            SDL_SetRenderClipRect(r, &clip); // the game drawing may change it
            continue;
        }
        const layout::Element* e = lay_.element(it.element);
        if (!e) continue;
        const int state = layout::item_state(it, *e, o.port);
        const layout::Rect& ex = e->extent;
        for (const auto& part : e->parts) {
            if (part.state >= 0 && part.state != state) continue;
            SDL_FRect pd = dst;
            if (part.has_bounds && ex.w > 0 && ex.h > 0) {
                float fx = (part.bounds.x - ex.x) / ex.w, fy = (part.bounds.y - ex.y) / ex.h;
                float fw = part.bounds.w / ex.w, fh = part.bounds.h / ex.h;
                if (it.flip) {
                    fx = 1 - fx - fw;
                    fy = 1 - fy - fh;
                }
                pd = {dst.x + fx * dst.w, dst.y + fy * dst.h, fw * dst.w, fh * dst.h};
            }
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
            SDL_SetTextureColorModFloat(t, cr, cg, cb);
            SDL_SetTextureAlphaModFloat(t, ca);
            if (it.flip) SDL_RenderTextureRotated(r, t, nullptr, &pd, 180.0, nullptr, SDL_FLIP_NONE);
            else SDL_RenderTexture(r, t, nullptr, &pd);
        }
    }
    SDL_SetRenderClipRect(r, nullptr);
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    return true;
}

} // namespace ae
