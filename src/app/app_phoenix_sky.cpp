#include "app.h"

// Phoenix's painted sky: a tall picture of the space waves 1-2 scroll
// through (PhoenixSky), put by the player in the artwork folder as
// phoenix_sky.png. PhoenixFx draws it where the game's space was (in every
// wave), at the game's place in the strip.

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
                if (SDL_Surface* c = SDL_ConvertSurface(s, SDL_PIXELFORMAT_XRGB8888)) {
                    SDL_DestroySurface(s);
                    s = nullptr;
                    // Opaque, as the game's picture (0xFFRRGGBB).
                    std::vector<uint32_t> px(size_t(c->w) * size_t(c->h));
                    for (int y = 0; y < c->h; ++y) {
                        const uint32_t* row = reinterpret_cast<const uint32_t*>(static_cast<const uint8_t*>(c->pixels) + size_t(y) * size_t(c->pitch));
                        for (int x = 0; x < c->w; ++x) px[size_t(y) * size_t(c->w) + size_t(x)] = row[x] | 0xFF000000u;
                    }
                    const uint32_t* src = px.data();
                    ok = built->build(src, c->w, c->h, ae::PhoenixFx::kFactor);
                    SDL_DestroySurface(c);
                }
                if (s) SDL_DestroySurface(s);
            }
            if (ok) ph_sky = std::move(built);
            ph_sky_state = ok ? 2 : 4;
        });
        return;
    }
    if (state == 2) {
        if (ph_sky_thread.joinable()) ph_sky_thread.join();
        ph_sky_state = 3;
        SDL_Log("phoenix sky: ready, %d lines x%d", ph_sky->length(), ph_sky->scale());
    }
}

void App::release_phoenix_sky() {
    if (ph_sky_thread.joinable()) ph_sky_thread.join();
    ph_fx.sky_picture = nullptr;
    ph_sky.reset();
    ph_sky_state = 0;
}

} // namespace ae::app
