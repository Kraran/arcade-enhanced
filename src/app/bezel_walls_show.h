// The walls of the recess around the game, as the application draws them.
// app_bezel_walls.cpp.
#pragma once

#include "core/bezel_walls.h"
#include "gorf_bezel_show.h"

namespace ae::app {

struct BezelWallsShow {
    BezelWallsShow(const ae::BezelWalls* w, const std::filesystem::path& folder) : walls(w), pictures(folder, {"cadre-parois.png"}) {}
    const ae::BezelWalls* walls;
    BezelPictures pictures;
    ae::BezelMirror mirror;
    std::vector<uint32_t> cells; // a vector game's picture, made smaller
    // What is drawn, kept from a picture to the next.
    std::vector<SDL_Vertex> points;
    std::vector<int> corners;
};

} // namespace ae::app
