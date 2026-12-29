// Galaga's living bezel (core/galaga_bezel.h) as the application holds it: its
// supplied pictures. app_galaga_bezel.cpp.
#pragma once

#include "core/galaga_bezel.h"
#include "gorf_bezel_show.h"

namespace ae::app {

struct GalagaBezelShow {
    enum Picture { Side, Below, Above, Pieces, Trails };
    explicit GalagaBezelShow(const std::filesystem::path& folder)
        : pictures(folder, {"cadre-cote.png", "cadre-bas.png", "cadre-haut.png", "pieces.png", "fond.png"}) {}
    BezelPictures pictures;
};

} // namespace ae::app
