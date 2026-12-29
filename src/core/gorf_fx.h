// Animated explosions and lights for Gorf, on the smooth motion's finer grid.
// What the player hits bursts into sparks of its own colours, with a flash
// and a shock wave, in place of the game's little cloud; the ship goes up in a
// fireball that throws burning pieces. The flagship sheds sparks with each
// piece shot off it, and its own long explosion (kept: the game's finest)
// starts with a blast. The rays the last ship goes up in, which the game cuts
// at the edges of its bitmap, are drawn on past them. The shots light what they pass,
// and the force fields (missions 1 and 5) have a faint halo of their colour.
#pragma once

#include "gorf.h"
#include "gorf_motion.h"
#include "spill.h"

#include <array>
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

    // The explosions go on out of the picture, up to kMargin game pixels away.
    static constexpr int kMargin = kSpillMargin;
    using Box = SpillBox;
    // What of them leaves the picture at time t: false when nothing does. Else
    // `out` is the part `box`, to be laid over what is around the picture:
    // premultiplied colours, the top byte tells how much they hide. The
    // part of the box within the picture is what draw() already shows.
    bool spill(double t, int k, std::vector<uint32_t>& out, Box& box) const;

    bool active() const { return !dots_.empty() || !sparks_.empty() || !pieces_.empty() || !blasts_.empty(); }
    int enemies() const { return enemies_; } // blown up since the start, for the tests
    int ships() const { return ships_; }
    int flagships() const { return flagships_; }
    int chips() const { return chips_; }
    // The game's rays past the edges of its bitmap: the pixels lit now.
    struct Dot {
        int x, y; // upright, in game pixels; out of the picture too
        uint32_t colour;
    };
    const std::vector<Dot>& dots() const { return dots_; }
    // What the explosions shine with at display time t, for the bezel around
    // the picture (gorf_panel.h). Those the game draws itself too, when
    // `explosions` is off.
    struct Shine {
        float x, y;                 // game pixels
        float size;                 // 1: an enemy's
        std::array<float, 3> light; // 0 to 1
    };
    std::vector<Shine> shines(double t) const;
    // How much of the force field's halo there is, 0 to 1, for the tests.
    float field_light() const;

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
    struct Flash { // the light of a blast, on the bezel
        float x, y, size;
        uint32_t colour;
        double born;
        float life;
    };
    struct Ray {
        Gorf::Ray way;
        int step = 0;
    };
    struct Column { // of the force field
        int top = 0;
        float before = 0.0f, now = 0.0f; // its light, a frame ago and now
    };
    void follow_rays(const Gorf& g);
    void follow_field(const Gorf& g);
    void draw_field(double t, int k, std::vector<uint32_t>& out) const;
    void burst(const Gorf& g, float x, float y, float scale, int sparks, double born);
    template <class C> void draw_explosions(C& c, double t, float s) const;
    float random(float from, float to);

    std::vector<Spark> sparks_;
    std::vector<Piece> pieces_;
    std::vector<Blast> blasts_;
    std::vector<Flash> flashes_;
    std::vector<Ray> rays_;     // still going
    std::vector<uint8_t> lit_;  // by the rays, the picture and its margins; drawn by exclusive or, as the game does
    std::vector<Dot> dots_;
    std::array<Column, size_t(Gorf::kFieldWidth)> field_{};
    int field_left_ = 0;
    uint32_t field_colour_ = 0;
    float rays_x_ = 0.0f, rays_y_ = 0.0f; // where the last one began
    int most_near_ = 0;         // of the game's own pixels there, the most seen
    float flagship_x_ = Gorf::kScreenWidth / 2.0f, flagship_y_ = 90.0f;
    double ship_born_ = -1000.0; // the ship's last explosion
    uint64_t frame_ = 0;
    bool valid_ = false;
    uint32_t seed_ = 1;
    int enemies_ = 0, ships_ = 0, flagships_ = 0, chips_ = 0;
};

} // namespace ae
