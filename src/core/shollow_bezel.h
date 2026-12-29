// Satan's Hollow's 21:9 bezel, alive: what shines in the game (the storm's
// lightning, the lava, Satan and the fire he breathes, what blows up near an
// edge) lights its reliefs, each
// from the side it is on, and so do its corners' flames (shollow_flames.h).
// Everything is a function of time: a pause holds it still, a
// rewind goes back through it.
#pragma once

#include "shollow_fx.h"
#include "shollow_motion.h"
#include "shollow_scene.h"

#include <array>
#include <vector>

namespace ae {

// Something that shines in the game's picture.
struct ShollowLamp {
    float x = 0.0f, y = 0.0f; // game pixels
    std::array<float, 3> light{};
    float reach = 300.0f; // where it has lost half its strength
    bool close = false;   // lights what is beside it, little further
};

class ShollowGlow {
public:
    using Rgb = std::array<float, 3>;
    // What the picture shows at display time t.
    void update(const SatansHollow& s, const ShollowMotion& motion, const ShollowFx& fx, const ShollowScene* scene, double t);
    // How much of an explosion of this size reaches the bezel from there: all
    // of it against an edge of the picture, less and less further in, 0 to 1.
    static float near_edge(float x, float y, float size);

    const std::vector<ShollowLamp>& lamps() const { return lamps_; }
    float dim() const { return dim_; }   // of the bezel's own light, 1 without a storm
    float heat() const { return heat_; } // for the flames
    // The light that comes to a place of the bezel (in game pixels, outside
    // the picture mostly) from the side, from below and from above. The
    // corners' flames too: `floor` is the light they give there.
    struct Light {
        Rgb side{}, below{}, above{};
    };
    Light at(float x, float y, float floor) const;

private:
    std::vector<ShollowLamp> lamps_;
    float dim_ = 1.0f, heat_ = 0.0f, flicker_ = 1.0f;
    double last_ = -1.0;
};

} // namespace ae
