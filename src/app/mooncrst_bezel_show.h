// Moon Cresta's living bezel (core/mooncrst_bezel.h) as the application holds it: its
// supplied pictures. app_mooncrst_bezel.cpp.
#pragma once

#include "core/mooncrst_bezel.h"
#include "gorf_bezel_show.h"

namespace ae::app {

struct MoonCrestaBezelShow {
    enum Picture { Outside, Cockpit, Pieces, Shine };
    explicit MoonCrestaBezelShow(const std::filesystem::path& folder)
        : pictures(folder, {"dehors.png", "cockpit.png", "pieces.png", "lumiere.png"}) {}
    // The bezel over its own picture, drawn at `all`; the game's opening is left as it is.
    void draw(SDL_Renderer* r, const SDL_FRect& all, const SDL_Rect& clip, const ae::MoonCrestaBezel& bezel, double t) const;
    BezelPictures pictures;
};

} // namespace ae::app
