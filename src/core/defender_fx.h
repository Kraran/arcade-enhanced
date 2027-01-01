// Animated explosions and lights for Defender, on the smooth motion's finer
// grid. What the player hits bursts into sparks of its own colours, with a
// flash and a shock wave, in place of the blocks the game throws; the ship
// goes up in a fireball and the game's own shower of sparks, each at its
// place there, glows and leaves a trail. The laser, the shots and the ship's
// flame light what they pass.
#pragma once

#include "defender.h"
#include "defender_motion.h"
#include "spill.h"

#include <array>
#include <cstdint>
#include <vector>

namespace ae {

class DefenderWarp;

class DefenderFx {
public:
    bool explosions = true; // the motion then leaves the game's out (hide_blasts)
    bool lights = true;
    bool waves = false; // a smart bomb's victims last until its wave (defender_warp.h) is on them

    void reset();
    // After every emulated frame, and after the motion's update.
    void update(const Defender& d, const DefenderMotion& motion);
    // Adds the effects at display time t (in emulated frames) to `out`, the
    // picture k times larger.
    void draw(const DefenderMotion& motion, double t, int k, std::vector<uint32_t>& out) const;
    // What of the explosions leaves the picture (see spill.h): false when nothing does.
    bool spill(const DefenderMotion& motion, double t, int k, std::vector<uint32_t>& out, SpillBox& box, const DefenderWarp* warp = nullptr) const;

    bool active() const { return !sparks_.empty() || !blasts_.empty(); }
    int hits() const { return hits_; } // blown up since the start, for the tests
    int ships() const { return ships_; }

private:
    // Places are in the world across (pixels), as the explosions stay there
    // while the ship flies on.
    struct Spark {
        float x, y, vx, vy;
        uint32_t colour;
        double born;
        float life, size;
    };
    struct Blast {
        float x, y, scale;
        uint32_t colour;
        double born;
        bool fire = false; // the ship's
    };
    // Hit by the bomb, still whole until `until`.
    struct Doomed {
        float x, y; // the top left corner
        int w = 0;
        std::vector<uint32_t> px; // 0: nothing there
        double until;
    };
    void burst(float x, float y, float scale, int sparks, const std::vector<uint32_t>& colours, double born);
    void draw_explosions(SpillCanvas& c, const DefenderMotion& motion, double t, float s) const;
    float random(float from, float to);

    std::vector<Spark> sparks_;
    std::vector<Blast> blasts_;
    std::vector<Doomed> doomed_;
    double bomb_ = -1e9; // when the last one went, and where
    float bomb_x_ = 0.0f, bomb_y_ = 0.0f;
    uint32_t laser_ = 0, shot_ = 0; // their colours now
    uint64_t frame_ = 0;
    bool valid_ = false;
    uint32_t seed_ = 1;
    int hits_ = 0, ships_ = 0;
};

} // namespace ae
