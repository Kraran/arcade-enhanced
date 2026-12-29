// Galaxian's living bezel (core/galaxian_bezel.h) as the application holds it: its
// supplied pictures. app_galaxian_bezel.cpp.
#pragma once

#include "core/galaxian_bezel.h"
#include "gorf_bezel_show.h"

namespace ae::app {

struct GalaxianBezelShow {
    enum Picture { Side, Below, Above, Recess, Trails, Planets };
    explicit GalaxianBezelShow(const std::filesystem::path& folder)
        : pictures(folder, {"creux-cote.png", "creux-bas.png", "creux-haut.png", "creux.png", "cometes.png", "planetes.png"}) {}
    // The bezel over its own picture, drawn at `all`; the game's opening is left as it is.
    void draw(SDL_Renderer* r, const SDL_FRect& all, const SDL_Rect& clip, const ae::GalaxianBezel& bezel, double t) const;
    BezelPictures pictures;
};

} // namespace ae::app
