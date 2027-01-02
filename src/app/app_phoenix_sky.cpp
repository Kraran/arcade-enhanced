#include "app.h"

// Phoenix: prepare the complete sky off the presentation thread.

namespace ae::app {

namespace {

// The picture's file, in the folders the artwork is looked for in.
fs::path find_sky(const fs::path& artwork_dir, fs::path dir, bool layers) {
    std::error_code ec;
    if (!dir.has_filename()) dir = dir.parent_path();
    for (int up = 0; up < 4 && !dir.empty(); ++up) {
        const fs::path a = up == 0 ? artwork_dir : dir / "artwork";
        const fs::path c = a / "phoenix_sky.png";
        if (layers) {
            const auto group = a / "phoenix_sky";
            if (fs::exists(group / "01-fond.png", ec) && fs::exists(group / "02-etoiles.png", ec) &&
                fs::exists(group / "03-planetes-cometes.png", ec)) return group;
        } else if (fs::exists(c, ec)) return c;
        const fs::path parent = dir.parent_path();
        if (parent == dir) break;
        dir = parent;
    }
    return {};
}

bool load_plane(const fs::path& file, ae::PhoenixSky& plane, bool alpha) {
    SDL_Surface* raw = SDL_LoadPNG(path_str(file).c_str());
    if (!raw) return false;
    SDL_Surface* s = SDL_ConvertSurface(raw, SDL_PIXELFORMAT_ARGB8888);
    SDL_DestroySurface(raw);
    if (!s) return false;
    // Filter premultiplied colours so transparent edges don't acquire black fringes.
    bool ok = s->pitch == s->w * 4;
    if (ok && alpha)
        ok = SDL_PremultiplyAlpha(s->w, s->h, s->format, s->pixels, s->pitch,
                                  s->format, s->pixels, s->pitch, false);
    if (ok) ok = plane.build(static_cast<const uint32_t*>(s->pixels), s->w, s->h, ae::PhoenixFx::kFactor);
    SDL_DestroySurface(s);
    return ok;
}

} // namespace

bool App::phoenix_sky() const {
    return phoenix() && settings.gal_stars && game_started && ph_sky_state.load() == 3 &&
           static_cast<const ae::Phoenix&>(*seen_board).sky_wave();
}

void App::phoenix_sky_poll() {
    const int state = ph_sky_state.load();
    if (state == 0 && phoenix() && settings.gal_stars) {
        ph_sky_state = 1;
        ph_sky_thread = std::thread([this, art = artwork_dir, base = base_dir] {
            auto built = std::make_unique<ae::PhoenixSky>();
            const auto dir = find_sky(art, base, true);
            bool ok = false;
            if (!dir.empty()) {
                ae::PhoenixSky overlay;
                ok = load_plane(dir / "01-fond.png", *built, false) &&
                     load_plane(dir / "02-etoiles.png", overlay, true) &&
                     built->install(ae::PhoenixSky::Layer::Stars, overlay) &&
                     load_plane(dir / "03-planetes-cometes.png", overlay, true) &&
                     built->install(ae::PhoenixSky::Layer::Foreground, overlay, uint32_t(SDL_GetPerformanceCounter()));
                if (!ok) SDL_Log("Phoenix: invalid parallax artwork, trying single sky");
            }
            if (!ok) {
                const auto file = find_sky(art, base, false);
                ok = !file.empty() && load_plane(file, *built, false);
            }
            if (ok) ph_sky = std::move(built);
            ph_sky_state = ok ? 2 : 4;
        });
        return;
    }
    if (state == 2) {
        if (ph_sky_thread.joinable()) ph_sky_thread.join();
        ph_sky_state = 3;
        SDL_Log("phoenix sky: ready, %s, %d lines x%d", ph_sky->parallax() ? "parallax" : "single", ph_sky->length(), ph_sky->scale());
    }
}

void App::release_phoenix_sky() {
    if (ph_sky_thread.joinable()) ph_sky_thread.join();
    ph_fx.sky_picture = nullptr;
    ph_sky.reset();
    ph_sky_state = 0;
}

} // namespace ae::app
