// Asteroids Deluxe's living bezel (core/astdelux_bezel.h) as the application holds it:
// its supplied picture. app_astdelux_bezel.cpp.
#pragma once

#include "core/astdelux_bezel.h"
#include "gorf_bezel_show.h"

namespace ae::app {

struct AstdeluxBezelShow {
    explicit AstdeluxBezelShow(const std::filesystem::path& folder) : pictures(folder, {"cadre.png"}) {}
    // What moves and shines on the bezel, over its own picture: `all` is where the whole
    // bezel is.
    void draw_bezel(SDL_Renderer* r, const SDL_FRect& all, const SDL_Rect& clip, const ae::AstdeluxBezel& bezel, double t) const;
    BezelPictures pictures; // the signs and the rocket
};

} // namespace ae::app
