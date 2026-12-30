// The walls of the recess that a supplied 21:9 bezel has around the game: where
// they start and where they end, for each game that has one. They mirror what
// shines near the edges of the picture (bezel_mirror.h). tools/bezel_walls.py
// reads the shapes in bezel_walls.cpp and makes the picture of each one's walls.
#pragma once

#include "bezel_mirror.h"

#include <array>
#include <string_view>

namespace ae {

struct BezelWalls {
    using Rgb = BezelMirror::Rgb;
    // A line around the screen: its sides (those on the left and on the right may
    // lean), the radius of its corners, how much its sides bulge.
    struct Line {
        float left_top, left_foot, right_top, right_foot, top, foot;
        float corner, bow_x, bow_y;
    };
    std::string_view view;   // of the layout
    std::string_view folder; // of cadre-parois.png, in artwork/
    float width, height;     // of the drawing: the unit of what follows
    float game_x, game_y, game_wide, game_high; // to know that drawing from another
    Line floor, rim;
    float sides = 1.0f; // how much the walls on the left and on the right take: less when the game is far from them
    float ground = 0.65f; // taken from what shines all along an edge (see BezelMirror::update)

    // The one of that view; none: nullptr.
    static const BezelWalls* find(std::string_view view);

    // A point of a wall: `u` along it, 0 to 1 from the top or from the left, `v`
    // from the screen (0) to the rim (1). Where two walls meet, theirs are the same.
    std::array<float, 2> at(BezelMirror::Side s, float u, float v) const;
    // The light there. Round a corner, one wall's goes softly into the other's.
    Rgb light(const BezelMirror& m, BezelMirror::Side s, float u, int deep) const;

private:
    std::array<float, 2> on(const Line& l, BezelMirror::Side s, float u) const;
};

} // namespace ae
