// What brings Donkey Kong's 21:9 bezel to life, as the application holds it
// (core/dkong_bezel.h). app_dkong_bezel.cpp.
#pragma once

#include "core/dkong_bezel.h"
#include "gorf_bezel_show.h"

namespace ae::app {

struct DonkeyKongBezelShow {
    enum Picture { Side, Below, Above, Pieces, Behind };
    explicit DonkeyKongBezelShow(const std::filesystem::path& folder)
        : pictures(folder, {"cadre-cote.png", "cadre-bas.png", "cadre-haut.png", "cadre-pieces.png", "cadre-fond.png"}) {}
    BezelPictures pictures;
};

} // namespace ae::app
