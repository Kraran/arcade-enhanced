// Animated explosions for Donkey Kong, on the smooth motion's finer grid. What
// the hammer smashes bursts: a barrel into planks and bits of its own
// colours, a fireball into embers, with a flash and a shock wave, in place of
// the game's blue ring (sprites 60-63, while everything stops). Kong hitting
// the ground, the last rivet pulled, raises dust and debris.
#pragma once

#include "dkong.h"

#include <cstdint>
#include <vector>

namespace ae {

class DonkeyKongFx {
public:
    static constexpr double kFlashFrames = 9.0, kRingFrames = 20.0;
    static constexpr double kPlankFrames = 66.0;

    void reset();
    // After every emulated frame.
    void update(const DonkeyKong& dk);
    // Adds the effects at display time t (in emulated frames) to `out`, the
    // upright picture k times larger.
    void draw(double t, int k, std::vector<uint32_t>& out) const;

    bool active() const { return !blasts_.empty() || !sparks_.empty() || !planks_.empty() || !dust_.empty(); }
    int barrels_burst() const { return barrels_; } // seen since the start, for the tests
    int others_burst() const { return others_; }
    int crashes() const { return crashes_; }

private:
    struct Spark { // a dot of the picture, or an ember
        float x, y, vx, vy, fall;
        uint32_t colour;
        double born;
        float life, size;
    };
    struct Plank { // a piece of wood, tumbling
        float x, y, vx, vy, angle, turn, length, width;
        uint32_t colour;
        double born;
    };
    struct Blast {
        float x, y, scale;
        uint32_t colour;
        double born;
    };
    struct Dust { // a cloud, spreading and fading
        float x, y, vx, vy, size, life;
        double born;
    };
    void burst(const DonkeyKong& dk, const uint8_t* sprite, double born);
    void crash(double born, float x, float y);
    float random(float from, float to);

    std::vector<Spark> sparks_;
    std::vector<Plank> planks_;
    std::vector<Blast> blasts_;
    std::vector<Dust> dust_;
    DonkeyKong::SpriteList list_{};
    uint64_t frame_ = 0;
    bool valid_ = false;
    uint32_t seed_ = 1;
    int barrels_ = 0, others_ = 0, crashes_ = 0;
};

} // namespace ae
