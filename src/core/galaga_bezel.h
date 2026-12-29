// Galaga's 21:9 bezel, alive. Its creatures hover, beat their wings, sway their
// tails and work their legs and claws, and loop the loop now and then. They follow
// the game: at each new stage they take off, the stars rush by, and they fly back in
// one behind the other, round a loop, to their places, as the enemies do on the
// screen; one of the same family is knocked back when an enemy blows up; all are
// furious when the fighter is lost; during a challenging stage whole squadrons
// loop. The stars run with the game's. The blue trails carry waves of light: cyan
// with the tractor beam, red at a death, gold for a fighter won. What shines in the
// game lights the planets, the creatures and the recess around the screen.
// Everything but the events is a function of time: a pause holds it still.
// No light over a large part of it beats more than three times a second.
#pragma once

#include "bezel_light.h"
#include "galaga.h"

#include <array>
#include <cstdint>
#include <span>
#include <vector>

namespace ae {

class GalagaBezel {
public:
    using Rgb = std::array<float, 3>;
    // The bezel and the game in it, in units of two of the bezel's.
    static constexpr float kWidth = 4000.0f, kHeight = 1714.5f;
    static constexpr float kGameX = 1523.5f, kGameY = 338.0f, kGameWide = 944.0f, kGameHigh = 1259.0f;
    // The screen's opening, and the recess around it.
    static constexpr float kOpenLeft = 1500.0f, kOpenTop = 334.0f, kOpenRight = 2491.0f, kOpenFoot = 1601.5f, kWall = 28.0f;
    // How much of the bezel's own light is left: it shares it with the lamps.
    static constexpr float kDim = 0.88f;

    struct Cell {
        float x, y, w, h;
    };
    // Something of a creature that moves: it turns about `x`, `y`, up to `to_x`, `to_y`.
    struct Limb {
        float x, y, to_x, to_y;
        float wide; // on each side, its length being 1
        float turn, much; // the way it goes, how far (radians)
        int kind;   // 0 beats, 1 sways like a tail, 2 a claw, 3 beats against the others
    };
    enum Kind { Fly, Tailed, Scorpion, Crab, Family, kKinds };
    struct Piece {
        int kind, squad;
        Cell box;         // in the drawing
        Cell cell, rough; // in the pieces' picture; rough: lit from the side, from below, from above, its shadow, two pixels between them
        int limb, limbs;
        std::array<std::array<float, 2>, 2> eyes; // 0, 0: none
    };
    static std::span<const Piece> pieces();

    GalagaBezel();
    void reset();
    // After every emulated frame. Times are those of App::display_time(): from
    // the last frame's number to the next one's.
    void update(const Galaga& g);

    // What lights the bezel at time t, in game pixels.
    std::vector<BezelLamp> lamps(double t) const;

    // Where a creature is and how it holds itself.
    struct Pose {
        float x = 0.0f, y = 0.0f, roll = 0.0f, size = 1.0f; // from its place in the drawing
        std::array<float, 4> beat{}; // of each kind of limb, -1 to 1
        float glow = 0.0f;           // knocked: lit by the blast
        float eyes = 0.0f;
    };
    Pose pose(size_t piece, double t) const;
    // A point of the drawing, as the creature now holds it.
    static std::array<float, 2> place(const Piece& p, const Pose& pose, float x, float y);

    // The light in the blue trails at a place.
    Rgb trail(float x, float y, double t) const;

    // The small stars, over the whole bezel, and how much the drawing's big ones shine.
    struct Star {
        float x, y, size, tail; // the tail: up, under 0 down
        Rgb light;
    };
    static constexpr int kStars = 300;
    Star star(int which, double t) const;
    float big_star(int which, double t) const;

    static constexpr float kFlightFrames = 400.0f, kLoopFrames = 104.0f;
    bool flying(double t) const;

private:
    // Follows something softly: its last two values.
    struct Soft {
        float was = 0.0f, now = 0.0f;
        void follow(float to, float share) {
            was = now;
            now += (to - now) * share;
        }
        float at(float u) const { return was + (now - was) * u; }
    };
    // Something that goes on, faster or slower.
    struct Course {
        double was = 0.0, now = 0.0;
        void go(double step) {
            was = now;
            now += step;
        }
        double at(float u) const { return was + (now - was) * double(u); }
    };
    struct Flash {
        float x, y;
        double at;
    };
    float between(double t) const;
    float fury(double t) const;
    void knock_one(int kind, float x, double now);

    std::array<Course, kKinds> beat_;
    std::vector<double> loop_, hurt_; // of each creature, when it last began
    std::vector<int> rank_;           // its place in its squadron
    std::array<int, 8> next_{};
    std::vector<Flash> flashes_;
    double flight_, dead_, extra_, shot_;
    float shot_x_ = 112.0f, dead_x_ = 112.0f, beam_x_ = 112.0f, beam_y_ = 150.0f;
    Soft beam_, playing_, speed_;
    Course sky_, wave_;
    std::array<uint8_t, 64> codes_{};
    int stage_ = -1;
    bool pair_ = false;
    GalagaWatcher watch_;
    uint64_t frame_ = 0;
    bool valid_ = false;
};

} // namespace ae
