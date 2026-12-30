// Asteroids Deluxe's living bezel (core/astdelux_bezel.h) as the application holds it:
// its supplied pictures, and the painting put together behind the game.
// app_astdelux_bezel.cpp.
#pragma once

#include "core/astdelux_bezel.h"
#include "gorf_bezel_show.h"

namespace ae::app {

struct AstdeluxBezelShow {
    enum Picture { Sky, Painting, Signs };
    explicit AstdeluxBezelShow(const std::filesystem::path& folder)
        : pictures(folder, {"ciel.png", "peinture.png", "cadre.png"}) {}
    ~AstdeluxBezelShow();
    AstdeluxBezelShow(const AstdeluxBezelShow&) = delete;
    AstdeluxBezelShow& operator=(const AstdeluxBezelShow&) = delete;
    // The painting, added to what is there (the game): `all` is where the whole bezel
    // is, `light` what is left of each colour over the game (the overlay comes after).
    void draw_painting(SDL_Renderer* r, const SDL_FRect& all, const SDL_FRect& game, const SDL_Rect& clip, const std::array<float, 3>& light, const ae::AstdeluxBezel& bezel, double t);
    // What moves and shines on the bezel, over its own picture.
    void draw_bezel(SDL_Renderer* r, const SDL_FRect& all, const SDL_Rect& clip, const ae::AstdeluxBezel& bezel, double t) const;
    BezelPictures pictures;

private:
    SDL_Texture* scene_ = nullptr; // the painting, as large as it is seen
};

} // namespace ae::app
