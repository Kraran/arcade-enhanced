#include "app.h"

// Phoenix's painted sky: a tall picture of the space waves 1-2 scroll
// through (PhoenixSky), put by the player in the artwork folder as
// phoenix_sky.png. Shown under the game's picture (added to it), which
// leaves out its own background, at the game's place in the strip.

namespace ae::app {

namespace {

// The picture's file, in the folders the artwork is looked for in.
std::string find_sky(const fs::path& artwork_dir, fs::path dir) {
    std::error_code ec;
    if (!dir.has_filename()) dir = dir.parent_path();
    for (int up = 0; up < 4 && !dir.empty(); ++up) {
        const fs::path a = up == 0 ? artwork_dir : dir / "artwork";
        const fs::path c = a / "phoenix_sky.png";
        if (fs::exists(c, ec)) return path_str(c);
        const fs::path parent = dir.parent_path();
        if (parent == dir) break;
        dir = parent;
    }
    return {};
}

} // namespace

bool App::phoenix_sky() const {
    return phoenix() && settings.gal_stars && game_started && ph_sky_state.load() == 3 &&
           static_cast<const ae::Phoenix&>(*board).sky_wave();
}

void App::phoenix_sky_poll() {
    const int state = ph_sky_state.load();
    if (state == 0 && phoenix() && settings.gal_stars) {
        const std::string path = find_sky(artwork_dir, base_dir);
        if (path.empty()) {
            ph_sky_state = 4;
            return;
        }
        ph_sky_state = 1;
        // A large picture (some 20000 lines): read away from the frames.
        ph_sky_thread = std::thread([this, path] {
            auto built = std::make_unique<ae::PhoenixSky>();
            bool ok = false;
            if (SDL_Surface* s = SDL_LoadPNG(path.c_str())) {
                if (SDL_Surface* c = SDL_ConvertSurface(s, SDL_PIXELFORMAT_RGBA32)) {
                    SDL_DestroySurface(s);
                    s = nullptr;
                    std::vector<uint32_t> px;
                    const uint32_t* src = static_cast<const uint32_t*>(c->pixels);
                    if (c->pitch != c->w * 4) {
                        px.resize(size_t(c->w) * size_t(c->h));
                        for (int y = 0; y < c->h; ++y)
                            std::memcpy(&px[size_t(y) * size_t(c->w)], static_cast<const uint8_t*>(c->pixels) + size_t(y) * size_t(c->pitch),
                                        size_t(c->w) * 4);
                        src = px.data();
                    }
                    ok = built->build(src, c->w, c->h);
                    SDL_DestroySurface(c);
                }
                if (s) SDL_DestroySurface(s);
            }
            if (ok) ph_sky = std::move(built);
            ph_sky_state = ok ? 2 : 4;
        });
        return;
    }
    if (state == 2 && renderer) {
        if (ph_sky_thread.joinable()) ph_sky_thread.join();
        // Textures of up to 4096 lines (or the renderer's limit).
        const int limit = int(SDL_GetNumberProperty(SDL_GetRendererProperties(renderer), SDL_PROP_RENDERER_MAX_TEXTURE_SIZE_NUMBER, 4096));
        ph_sky_chunk = std::clamp(limit, 256, 4096);
        const int w = ph_sky->width(), rows = ph_sky->rows();
        bool ok = w <= limit;
        for (int y = 0; ok && y < rows; y += ph_sky_chunk) {
            const int h = std::min(ph_sky_chunk, rows - y);
            SDL_Texture* t = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, w, h);
            if (!t) {
                ok = false;
                break;
            }
            SDL_SetTextureScaleMode(t, SDL_SCALEMODE_LINEAR);
            SDL_SetTextureBlendMode(t, SDL_BLENDMODE_NONE);
            SDL_UpdateTexture(t, nullptr, &ph_sky->pixels()[size_t(y) * size_t(w)], w * 4);
            ph_sky_tex.push_back(t);
        }
        ph_sky->release();
        if (!ok) {
            for (SDL_Texture* t : ph_sky_tex) SDL_DestroyTexture(t);
            ph_sky_tex.clear();
            SDL_Log("phoenix sky: no texture");
        }
        ph_sky_state = ok ? 3 : 4;
        SDL_Log("phoenix sky: %s, %d lines x%d, %zu textures", ok ? "ready" : "none", ph_sky->length(), ph_sky->scale(), ph_sky_tex.size());
    }
}

void App::draw_phoenix_sky(const SDL_FRect& g) {
    if (!ph_sky || ph_sky_tex.empty()) return;
    const double s = double(ph_sky->scale());
    const float w = float(ph_sky->width());
    const float line = g.h / float(ae::PhoenixSky::kLines);
    for (const ae::PhoenixSky::Span& sp : ae::PhoenixSky::spans(ph_fx.sky_rows(display_time()), ph_sky->length())) {
        // The span's lines of the picture, through the textures they lie in.
        const double a = sp.src * s, b = (sp.src + sp.lines) * s;
        for (size_t c = 0; c < ph_sky_tex.size(); ++c) {
            const double c0 = double(c) * ph_sky_chunk, c1 = c0 + ph_sky_chunk;
            const double lo = std::max(a, c0), hi = std::min(b, c1);
            if (hi <= lo) continue;
            const SDL_FRect src{0.0f, float(lo - c0), w, float(hi - lo)};
            const SDL_FRect dst{g.x, g.y + float(sp.dst + (lo - a) / s) * line, g.w, float((hi - lo) / s) * line};
            SDL_RenderTexture(renderer, ph_sky_tex[c], &src, &dst);
        }
    }
}

void App::release_phoenix_sky() {
    if (ph_sky_thread.joinable()) ph_sky_thread.join();
    for (SDL_Texture* t : ph_sky_tex) SDL_DestroyTexture(t);
    ph_sky_tex.clear();
    ph_sky.reset();
    ph_sky_state = 0;
}

} // namespace ae::app
