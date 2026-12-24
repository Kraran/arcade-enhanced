// Animated explosions and lights for Gorf, on the smooth motion's finer grid.
// What the player hits bursts into sparks of its own colours, with a flash
// and a shock wave, in place of the game's little cloud; the ship goes up in a
// fireball that throws burning pieces. The flagship sheds sparks with each
// piece shot off it, and its own long explosion (kept: the game's finest)
// starts with a blast. The shots light what they pass.
#pragma once

#include "gorf.h"
#include "gorf_motion.h"

#include <cstdint>
#include <vector>

namespace ae {

class GorfFx {
public:
    static constexpr double kFlashFrames = 9.0, kRingFrames = 22.0;

    bool explosions = true; // the motion then leaves the game's out (hide_blasts)
    bool lights = true;

    void reset();
    // After every emulated frame, and after the motion's update.
    void update(const Gorf& g, const GorfMotion& motion);
    // Adds the effects at display time t (in emulated frames) to `out`, the
    // upright picture k times larger.
    void draw(const GorfMotion& motion, double t, int k, std::vector<uint32_t>& out) const;

    bool active() const { return !sparks_.empty() || !pieces_.empty() || !blasts_.empty(); }
    int enemies() const { return enemies_; } // blown up since the start, for the tests
    int ships() const { return ships_; }
    int flagships() const { return flagships_; }
    int chips() const { return chips_; }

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
    };
    void burst(const Gorf& g, float x, float y, float scale, int sparks, double born);
    float random(float from, float to);

    std::vector<Spark> sparks_;
    std::vector<Piece> pieces_;
    std::vector<Blast> blasts_;
    float flagship_x_ = Gorf::kScreenWidth / 2.0f, flagship_y_ = 90.0f;
    double ship_born_ = -1000.0; // the ship's last explosion
    uint64_t frame_ = 0;
    bool valid_ = false;
    uint32_t seed_ = 1;
    int enemies_ = 0, ships_ = 0, flagships_ = 0, chips_ = 0;
};

} // namespace ae
