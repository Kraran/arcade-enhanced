// Made by tools/living_astdelux.py: do not edit.
#pragma once

#include "astdelux_bezel.h"

namespace ae::astdelux_pieces {

// The signs, left then right from the top, then the left rocket: place in the bezel, place in cadre.png.
inline constexpr AstdeluxBezel::Sign kSigns[] = {
    {128, 1426, 90, 86, 88, 0},
    {128, 1532, 90, 86, 180, 0},
    {128, 1638, 90, 86, 272, 0},
    {128, 1743, 90, 86, 364, 0},
    {3782, 1426, 90, 86, 0, 382},
    {3782, 1532, 90, 86, 92, 382},
    {3782, 1638, 90, 86, 184, 382},
    {3782, 1743, 90, 86, 276, 382},
    {130, 1900, 86, 380, 0, 0},
};

} // namespace ae::astdelux_pieces
