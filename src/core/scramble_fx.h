// Animated explosions and lights for Scramble, on the smooth motion's finer
// grid. What is hit bursts into its own dots with a flash, a shock wave and
// a fireball that throws burning pieces, the larger the more there was to
// burn (a fuel tank, the ship, the base), and the ship goes on burning as long as the game shows it
// blowing up. All of it stays where it happened, on the ground that goes by.
// The shots, the bombs, the engines, the meteors light what is around them.
#pragma once

#include "bezel_mirror.h"
#include "scramble.h"
#include "scramble_motion.h"
#include "spill.h"

#include <array>
#include <cstdint>
#include <vector>

namespace ae {

class ScrambleFx {
public:
    bool explosions = true; // the motion then leaves the game's out (hide_blasts)
    bool lights = true;

    void reset();
    // After every emulated frame, and after the motion's update.
    void update(const Scramble& s, const ScrambleMotion& motion);
    // Adds the effects at display time t (in emulated frames) to `out`, the
    // picture k times larger.
    void draw(const ScrambleMotion& motion, double t, int k, std::vector<uint32_t>& out) const;
    // What of the explosions leaves the picture (see spill.h): false when nothing does.
    bool spill(const ScrambleMotion& motion, double t, int k, std::vector<uint32_t>& out, SpillBox& box) const;

    // The engines and the meteors, for the walls of the bezel around the picture.
    static std::vector<BezelMirror::Flame> flames(const ScrambleMotion& motion, double t);

    bool active() const { return !sparks_.empty() || !pieces_.empty() || !blasts_.empty() || burning_; }
    int hits() const { return hits_; } // blown up since the start, for the tests
    int ships() const { return ships_; }

private:
    // Places are the picture's when the ground had gone 0 pixels.
    struct Spark {
        float vx, vy;
        double x;
        float y;
        uint32_t colour;
        double born;
        float life, size;
    };
    struct Piece { // burning: leaves a trail
        float vx, vy;
        double x;
        float y;
        double born;
        float life;
    };
    struct Blast {
        double x;
        float y, scale;
        uint32_t colour;
        double born;
        bool fire; // a fireball, not a flash alone
    };
    void burst(const Scramble& s, const Scramble::Blast& what, double ground, double born);
    void draw_lights(const ScrambleMotion& motion, double t, SpillCanvas& c, float k) const;
    void draw_explosions(SpillCanvas& c, double ground, double t, float k) const;
    float random(float from, float to);

    std::vector<Spark> sparks_;
    std::vector<Piece> pieces_;
    std::vector<Blast> blasts_;
    bool burning_ = false; // the ship
    double fire_x_ = 0.0, fire_since_ = 0.0;
    float fire_y_ = 0.0f;
    uint64_t frame_ = 0;
    bool valid_ = false;
    uint32_t seed_ = 1;
    int hits_ = 0, ships_ = 0;
};

} // namespace ae
