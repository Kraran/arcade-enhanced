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

#include <array>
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

    // The light the explosions throw round the picture at display time t, for
    // the cabinet's walls: places in game pixels. None without lights or explosions.
    struct Glow {
        float x, y, reach; // half as bright at this distance
        float r, g, b, power; // 0..1
    };
    std::vector<Glow> glows(double t) const;
    // What they give together at a point, in game pixels (inside the picture or not).
    static std::array<float, 3> lit(const std::vector<Glow>& glows, float x, float y);
    // How a living thing there takes it, 0 to about 1, and the place of the one
    // it notices most: the ship's fireball counts for more than it lights.
    static float alarming(const std::vector<Glow>& glows, float x, float y, float& from_x, float& from_y);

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
