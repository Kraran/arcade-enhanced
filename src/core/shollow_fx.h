// Animated explosions and lights for Satan's Hollow, on the smooth motion's
// finer grid. A demon that is hit bursts into its own dots, with a flash and a
// shock wave; Satan and the ship go up in a fireball that throws burning
// pieces, and the ship goes on burning as long as the game shows it blowing
// up, in place of its stars that come round again and again. The game's own
// debris stays, glowing. The shots, what the demons drop, Satan's column of
// fire and the shield light what is around them.
#pragma once

#include "shollow.h"
#include "shollow_motion.h"
#include "spill.h"

#include <array>
#include <cstdint>
#include <vector>

namespace ae {

class ShollowFx {
public:
    bool explosions = true; // the motion then leaves the game's out (hide_blasts)
    bool lights = true;

    void reset();
    // After every emulated frame, and after the motion's update.
    void update(const SatansHollow& s, const ShollowMotion& motion);
    // Adds the effects at display time t (in emulated frames) to `out`, the
    // picture k times larger.
    void draw(const SatansHollow& s, const ShollowMotion& motion, double t, int k, std::vector<uint32_t>& out) const;
    // What of the explosions leaves the picture (see spill.h): false when nothing does.
    bool spill(double t, int k, std::vector<uint32_t>& out, SpillBox& box) const;

    bool active() const { return !sparks_.empty() || !pieces_.empty() || !blasts_.empty() || burning_; }
    // What the explosions shine with at display time t, for the bezel around
    // the picture (shollow_bezel.h). Those the game draws itself too, when
    // `explosions` is off.
    struct Shine {
        float x, y;                 // game pixels
        float size;                 // 1: a demon's
        std::array<float, 3> light; // 0 to 1 and a little more
    };
    std::vector<Shine> shines(double t) const;
    // Blown up since the start, for the tests.
    int hits() const { return hits_; }
    int satans() const { return satans_; }
    int ships() const { return ships_; }

private:
    struct Spark {
        float x, y, vx, vy;
        uint32_t colour;
        double born;
        float life, size;
    };
    struct Piece { // burning: leaves a trail
        float x, y, vx, vy;
        double born;
        float life;
    };
    struct Blast {
        float x, y, scale;
        uint32_t colour;
        double born;
        bool fire; // a fireball, not a flash alone
    };
    struct Flash { // the light of a blast, on the bezel
        float x, y, size;
        uint32_t colour;
        double born;
        float life;
    };
    void burst(const SatansHollow& s, const SatansHollow::Sprite& what, float scale, bool fire, double born);
    void draw_lights(const ShollowMotion& motion, double t, SpillCanvas& c, float k) const;
    void draw_explosions(SpillCanvas& c, double t, float k) const;
    float random(float from, float to);

    std::vector<Spark> sparks_;
    std::vector<Piece> pieces_;
    std::vector<Blast> blasts_;
    std::vector<Flash> flashes_;
    bool burning_ = false; // the ship, by us
    bool wreck_ = false;   // the ship, by the game or by us
    float fire_x_ = 0.0f, fire_y_ = 0.0f;
    double fire_since_ = 0.0;
    std::array<SatansHollow::Sprite, size_t(SatansHollow::kSlots)> before_{};
    uint64_t frame_ = 0;
    bool valid_ = false;
    uint32_t seed_ = 1;
    int hits_ = 0, satans_ = 0, ships_ = 0;
};

} // namespace ae
