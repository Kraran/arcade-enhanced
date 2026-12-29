// Lunar Lander's living bezel (core/llander_panel.h) as the application holds it:
// its supplied pictures. app_lander_bezel.cpp.
#pragma once

#include "core/llander_panel.h"
#include "gorf_bezel_show.h"

namespace ae::app {

struct LanderBezelShow {
    enum Picture { Side, Below, Above, Bare, Lit, Ball, Moon, Pieces };
    explicit LanderBezelShow(const std::filesystem::path& folder)
        : pictures(folder, {"tableau-cote.png", "tableau-bas.png", "tableau-haut.png", "tableau-nu.png", "tableau-allume.png", "boule.png", "lune.png", "pieces.png"}) {}
    BezelPictures pictures;
};

} // namespace ae::app
