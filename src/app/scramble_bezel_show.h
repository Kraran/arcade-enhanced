// Scramble's living bezel (core/scramble_bezel.h) as the application holds it:
// its supplied pictures. app_scramble_bezel.cpp.
#pragma once

#include "core/bezel_mirror.h"
#include "core/scramble_bezel.h"
#include "gorf_bezel_show.h"

namespace ae::app {

struct ScrambleBezelShow {
    enum Picture { Side, Below, Above, Glow, Walls };
    explicit ScrambleBezelShow(const std::filesystem::path& folder)
        : pictures(folder, {"cadre-cote.png", "cadre-bas.png", "cadre-haut.png", "cadre-lueur.png", "cadre-parois.png"}) {}
    BezelPictures pictures;
    ae::BezelMirror mirror; // the walls around the screen
};

} // namespace ae::app
