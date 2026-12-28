// Animated explosions and lights for Spiders, on the smooth motion's finer
// grid. What the player hits bursts into sparks of its own colours, with a
// flash and a shock wave, in place of the game's little cloud; the ship goes
// up in a fireball that throws burning pieces, under the game's own long
// explosion (kept: its finest). The shots, what the spiders drop and the one
// on its thread light what they pass.
#pragma once

#include "spiders.h"
#include "spiders_motion.h"
#include "spill.h"

#include <cstdint>
#include <vector>

namespace ae {

class SpidersFx {
public:
    bool explosions = true; // the motion then leaves the game's out (hide_blasts)
    bool lights = true;

    void reset();
    // After every emulated frame, and after the motion's update.
    void update(const Spiders& s, const SpidersMotion& motion);
    // Adds the effects at display time t (in emulated frames) to `out`, the
    // picture k times larger.
    void draw(const SpidersMotion& motion, double t, int k, std::vector<uint32_t>& out) const;
    // What of the explosions leaves the picture (see spill.h): false when nothing does.
    bool spill(double t, int k, std::vector<uint32_t>& out, SpillBox& box) const;

    bool active() const { return !sparks_.empty() || !pieces_.empty() || !blasts_.empty(); }
    int hits() const { return hits_; } // blown up since the start, for the tests
    int ships() const { return ships_; }

private:
    struct Spark {
        float x, y, vx, vy;
        uint32_t colour;
        double born;
        float life, size;
    };
    struct Piece { // of the ship, burning: leaves a trail
        float x, y, vx, vy;
        uint32_t colour;
        double born;
        float life;
    };
    struct Blast {
        float x, y, scale;
        uint32_t colour;
        double born;
        bool fire = false; // the ship's: burns until the game's own explosion shows
    };
    void burst(float x, float y, float scale, int sparks, const uint32_t (&colours)[3], double born);
    void draw_explosions(SpillCanvas& c, double t, float s) const;
    float random(float from, float to);

    std::vector<Spark> sparks_;
    std::vector<Piece> pieces_;
    std::vector<Blast> blasts_;
    float ship_x_ = Spiders::kScreenWidth / 2.0f, ship_y_ = 230.0f;
    uint64_t frame_ = 0;
    bool valid_ = false;
    uint32_t seed_ = 1;
    int hits_ = 0, ships_ = 0;
};

} // namespace ae
