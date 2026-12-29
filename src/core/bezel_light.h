// The light a game's picture throws on the reliefs of the bezel around it:
// lamps, placed in game pixels, and what comes from them to a place, told
// apart by the side it comes from (each one has its own picture of the
// reliefs, added to the bezel).
#pragma once

#include <array>
#include <vector>

namespace ae {

// Something that shines in the game's picture.
struct BezelLamp {
    float x = 0.0f, y = 0.0f; // game pixels
    std::array<float, 3> light{};
    float reach = 300.0f; // where it has lost half its strength
    bool close = false;   // lights what is beside it, little further
};

struct BezelLight {
    using Rgb = std::array<float, 3>;
    Rgb side{}, below{}, above{};
};

// The light that comes to a place, outside the picture mostly: 2 at most, its
// colour kept.
BezelLight light_at(const std::vector<BezelLamp>& lamps, float x, float y);

// How much of an explosion reaches the bezel from there: all of it when it
// touches an edge of a picture w x h (`half` its own half size), less and less
// further in, nothing from `gone` pixels on. 0 to 1.
float light_near_edge(float x, float y, float w, float h, float half, float gone);

} // namespace ae
