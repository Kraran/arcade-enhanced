// Berzerk's living bezel (core/berzerk_bezel.h) as the application holds it:
// its supplied pictures. app_berzerk_bezel.cpp.
#pragma once

#include "core/berzerk_bezel.h"
#include "gorf_bezel_show.h"

namespace ae::app {

struct BerzerkBezelShow {
    enum Picture { Side, Below, Above, Glow };
    explicit BerzerkBezelShow(const std::filesystem::path& folder)
        : pictures(folder, {"cadre-cote.png", "cadre-bas.png", "cadre-haut.png", "cadre-lueur.png"}) {}
    BezelPictures pictures;
};

} // namespace ae::app
