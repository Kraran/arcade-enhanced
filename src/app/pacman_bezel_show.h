// Pac-Man's living bezel (core/pacman_bezel.h) as the application holds it: its
// supplied pictures. app_pacman_bezel.cpp.
#pragma once

#include "core/pacman_bezel.h"
#include "gorf_bezel_show.h"

namespace ae::app {

struct PacManBezelShow {
    enum Picture { Back, Pieces };
    explicit PacManBezelShow(const std::filesystem::path& folder) : pictures(folder, {"fond.png", "pieces.png"}) {}
    // `all`: where the whole bezel is. Its opening is left as it is.
    void draw(SDL_Renderer* r, const SDL_FRect& all, const SDL_Rect& clip, const ae::PacManBezel& bezel, double t) const;
    BezelPictures pictures;
};

} // namespace ae::app
