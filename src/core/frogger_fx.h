// Effects for Frogger, on the smooth motion's finer grid. A frog that falls in
// the river makes a splash (frogger_splash.h); one that is run over bursts
// into its own dots; one that gets home is greeted with gold, the lady it
// carries with hearts, a full board with fireworks. The river glitters and the
// cars have their lamps on.
#pragma once

#include "blast_paint.h"
#include "frogger.h"
#include "frogger_motion.h"
#include "frogger_splash.h"
#include "spill.h"

#include <cstdint>
#include <vector>

namespace ae {

class FroggerFx {
public:
    bool explosions = true; // the motion then leaves the game's drawings of a death out (hide_deaths)
    bool lights = true;
    bool textured = false; // the river and the road have their own (frogger_scene.h): no glitter, the lamps light the asphalt

    void reset();
    // After every emulated frame, and after the motion's update.
    void update(const Frogger& s, const FroggerMotion& motion);
    // Adds the effects at display time t (in emulated frames) to `out`, the
    // picture k times larger.
    void draw(const FroggerMotion& motion, double t, int k, std::vector<uint32_t>& out) const;
    // What leaves the picture (see spill.h): false when nothing does.
    bool spill(double t, int k, std::vector<uint32_t>& out, SpillBox& box) const;

    bool active() const { return !bits_.empty() || !waves_.empty() || !falls_.empty(); }
    int splashes() const { return splashes_; } // since the start, for the tests
    int crushed() const { return crushed_; }
    int greeted() const { return greeted_; }

private:
    enum class Shape { Spark, Star, Heart };
    struct Bit { // thrown from x, y
        Shape shape;
        float x, y, vx, vy, fall; // fall: pixels a frame, more every frame
        uint32_t colour;
        double born;
        float life, size;
    };
    struct Wave { // a flash, or a ring that spreads
        float x, y, reach, wide;
        uint32_t colour;
        double born;
        float life;
        bool flash;
    };
    struct Car {
        int row = 0, from = 0, to = 0; // in pixels of its row
    };
    void splash(const Frogger& s, const Frogger::Sprite& frog, float x, float y, double born);
    void crush(const Frogger& s, const Frogger::Sprite& frog, float x, float y, double born);
    void greet(float x, float y, const Frogger::Events& what, double born);
    void firework(double born);
    void find_cars(const Frogger& s);
    void draw_water(double t, int k, std::vector<uint32_t>& out) const;
    void draw_lamps(const FroggerMotion& motion, double t, int k, std::vector<uint32_t>& out) const;
    void draw_bursts(SpillCanvas& c, double t, float k) const;
    float random(float from, float to);

    std::vector<Bit> bits_;
    std::vector<Wave> waves_;
    std::vector<FroggerSplash> falls_;
    std::vector<Car> cars_;
    // The light of a car that goes to the right, from its front: out of 256.
    static constexpr int kBeamLong = 34, kBeamHigh = 28;
    mutable std::vector<uint8_t> beam_;
    mutable int beam_k_ = 0;
    Frogger::Sprite frog_; // the player's, the last time it was seen alive
    uint8_t code_ = 0;
    uint64_t frame_ = 0;
    bool valid_ = false;
    uint32_t seed_ = 1;
    int splashes_ = 0, crushed_ = 0, greeted_ = 0;
};

} // namespace ae
