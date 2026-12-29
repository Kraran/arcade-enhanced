// Animated explosions, lights and small effects for Donkey Kong, on the smooth
// motion's finer grid. What
// the hammer smashes bursts: a barrel into planks and bits of its own
// colours, a fireball into embers, with a flash and a shock wave, in place of
// the game's blue ring (sprites 60-63, while everything stops). Kong hitting
// the ground, the last rivet pulled, raises dust and debris. The fires and the
// hammer light what is around them, Mario raises a little dust as he lands, and
// the heart over him and Pauline beats, then breaks in two.
#pragma once

#include "dkong.h"
#include "dkong_motion.h"
#include "spill.h"

#include <array>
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
    // upright picture k times larger, its sprites where `motion` draws them.
    void draw(const DonkeyKongMotion& motion, double t, int k, std::vector<uint32_t>& out) const;

    // What of the explosions (and of Kong's crash) leaves the picture at time t, as
    // MoonCrestaFx::spill (the planks and the dust hide what is under them).
    bool spill(double t, int k, std::vector<uint32_t>& out, SpillBox& box) const;

    // What shines at display time t, for the bezel around the picture (dkong_bezel.h).
    struct Shine {
        float x, y;                 // game pixels
        std::array<float, 3> light; // 0 to 1
        bool blast;                 // something bursts; else a fire or the hammer
    };
    std::vector<Shine> shines(const DonkeyKongMotion& motion, double t) const;

    bool explosions = true; // what bursts, and Kong's crash
    bool lights = true;     // the lights, the dust as he lands and the heart (the motion then leaves the game's out)

    bool active() const { return !blasts_.empty() || !sparks_.empty() || !planks_.empty() || !dust_.empty() || !puffs_.empty() || !motes_.empty(); }
    int barrels_burst() const { return barrels_; } // seen since the start, for the tests
    int others_burst() const { return others_; }
    int crashes() const { return crashes_; }
    int landings() const { return landings_; }
    int hearts_broken() const { return hearts_; }
    int lit() const { return int(lamps_.size()); } // lights shown now

    struct Spark { // a dot of the picture, or an ember
        float x, y, vx, vy, fall;
        uint32_t colour;
        double born;
        float life, size;
    };
    struct Dust { // a cloud, spreading and fading
        float x, y, vx, vy, size, life;
        double born;
    };

private:
    void draw_explosions(SpillCanvas& to, double t, int k) const;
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
    struct Lamp { // a light, on the sprite of a slot
        int slot;
        float x, y, radius, strength;
        uint32_t colour;
        bool held; // the hammer in his hands: where his swing has it
    };
    // Where a lamp is at time t, and how strong.
    void lamp_at(const Lamp& l, const DonkeyKongMotion& motion, double t, float& x, float& y, float& strength) const;
    void light_up(const DonkeyKong& dk, const DonkeyKong::SpriteList& now);
    void follow_heart(const DonkeyKong& dk, const uint8_t* heart, double born);
    void draw_heart(double t, int k, std::vector<uint32_t>& out) const;
    void burst(const DonkeyKong& dk, const uint8_t* sprite, double born);
    void crash(double born, float x, float y);
    float random(float from, float to);

    std::vector<Spark> sparks_;
    std::vector<Plank> planks_;
    std::vector<Blast> blasts_;
    std::vector<Dust> dust_;
    std::vector<Dust> puffs_;  // under his feet
    std::vector<Spark> motes_; // of the heart
    std::vector<Lamp> lamps_;
    float hammer_left_ = 0.0f;
    int heart_ = 0; // its drawing, 0 none
    float heart_x_ = 0.0f, heart_y_ = 0.0f;
    double heart_born_ = 0.0, heart_broken_ = 0.0;
    std::array<uint32_t, 256> heart_picture_{};
    std::array<uint8_t, 256> heart_half_{}; // broken: 1 the left piece, 2 the right
    DonkeyKong::SpriteList list_{};
    uint64_t frame_ = 0;
    bool valid_ = false;
    uint32_t seed_ = 1;
    int barrels_ = 0, others_ = 0, crashes_ = 0, landings_ = 0, hearts_ = 0;
};

} // namespace ae
