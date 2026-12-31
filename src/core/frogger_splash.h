// The splash of a frog that falls in Frogger's river: it sinks, a crown of
// water rises around it and breaks into drops, a jet leaps up in the middle
// when the hole closes, and the ripples bend what the water shows. Seen from
// above at a slant: what is `high` pixels over the water is drawn as much higher.
#pragma once

#include "spill.h"

#include <array>
#include <cstdint>
#include <vector>

namespace ae {

class FroggerSplash {
public:
    struct Dot { // of the frog, from its middle
        float x, y;
        uint32_t colour;
    };
    static constexpr float kLife = 84.0f; // frames

    FroggerSplash(float x, float y, double born, uint32_t seed, std::vector<Dot> frog);
    double born() const { return born_; }

    // What is in the water: only its own dots change, not what floats. The picture is k times larger.
    void draw_water(double t, int k, int w, int h, std::vector<uint32_t>& out) const;
    // What is over it, which may leave the picture.
    void draw_air(SpillCanvas& c, double t, float k) const;

private:
    struct Drop {
        float a, from, out, up, start, size; // thrown at an angle, from this far, at these speeds
        float flight() const;
        float along(float age) const { return from + out * age; }
        float high(float age) const;
    };
    struct Bubble {
        float x, y, start, life, size;
    };
    float random(float from, float to);
    void draw_crown(SpillCanvas& c, float age, float k, bool front) const;
    void draw_jet(SpillCanvas& c, float age, float k) const;

    float x_, y_;
    double born_;
    uint32_t seed_;
    std::vector<Dot> frog_;
    std::vector<Drop> drops_;
    std::vector<Bubble> bubbles_;
    std::array<float, 3> teeth_{}; // of the crown: where they are
};

} // namespace ae
