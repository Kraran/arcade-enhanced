// Phoenix's living bezel (core/phoenix_bezel.h) as the application holds it: its
// supplied pictures. app_phoenix_bezel.cpp.
#pragma once

#include "core/phoenix_bezel.h"
#include "gorf_bezel_show.h"

namespace ae::app {

struct PhoenixBezelShow {
    enum Picture { Side, Below, Above, Pieces };
    explicit PhoenixBezelShow(const std::filesystem::path& folder)
        : pictures(folder, {"cadre-cote.png", "cadre-bas.png", "cadre-haut.png", "pieces.png"}) {}
    BezelPictures pictures;
};

} // namespace ae::app
