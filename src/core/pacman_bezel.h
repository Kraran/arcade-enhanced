// Pac-Man's 21:9 bezel, alive: its drawing is a cartoon, and plays along. The
// four Pac-Men of the corners bounce, blink and look at the player's; they chew
// with each dot. The boxer strikes for each ghost eaten. On the right the blue
// ghost trembles before the runner: an energizer makes both of them faster, it
// turns white when the game's do, and once one is eaten only its eyes are left,
// which fly away; it comes back from under the ring. The cherries swing while a
// fruit is out. Beads run on the white line of the ring for each dot, waves for
// the rest. All of them slump when a life is lost, and dance at the end of a maze.
// Everything but the events is a function of time: a pause holds it still.
// No light over a large part of it beats more than three times a second.
#pragma once

#include "pacman.h"
#include "pacman_bezel_pieces.h"

#include <array>
#include <cstdint>
#include <vector>

namespace ae {

class PacManBezel {
public:
    using Rgb = std::array<float, 3>;
    // The bezel and the game's opening in it, in the bezel's units.
    static constexpr float kWidth = 2128.0f, kHeight = 912.0f;
    static constexpr float kGameX = 844.0f, kGameY = 150.0f, kGameWide = 432.0f, kGameHigh = 576.0f;
    static constexpr float kRingX = 1060.0f, kRingY = 443.0f; // the middle of the ring

    PacManBezel() { reset(); }
    void reset();
    // After every emulated frame.
    void update(const PacMan& p);

    // A place of the drawing pulled, what is around with it: whole up to
    // `firm` of its reach, less and less further.
    struct Pull {
        float x, y, rx, ry, firm;
        float dx = 0.0f, dy = 0.0f, wide = 0.0f, high = 0.0f, turn = 0.0f;
    };
    // How a piece stands: bent, then turned, stretched and moved about a point.
    struct Pose {
        float x = 0.0f, y = 0.0f; // that point
        float dx = 0.0f, dy = 0.0f, turn = 0.0f, wide = 1.0f, high = 1.0f;
        float alpha = 1.0f;
        bool shut = false;  // its eyes
        float white = 0.0f; // the ghost, when the energizer runs out
        std::vector<Pull> pulls;
        std::array<float, 2> at(float px, float py) const;
    };
    Pose pose(int piece, double t) const;

    // The eyes of the eaten ghost: where, and how much of them is left.
    struct Eyes {
        float x, y, alpha;
    };
    Eyes eyes(double t) const;

    // The white line of the ring: its colour at a turn (0 to 1, clockwise from the
    // right) and how much of it covers the white.
    struct Tint {
        Rgb colour;
        float much;
    };
    Tint ring(float turn, double t) const;
    static std::array<float, 2> ring_edges(float turn); // how far from its middle

    // How bright all of it is: less while a life is lost.
    float light(double t) const;

    // For the tests: what was seen.
    int punches() const { return punches_; }
    int chews() const { return chews_; }
    int wins() const { return wins_; }
    int fruits() const { return fruits_; }
    bool scared() const { return scared_; }
    bool fruit_out() const { return fruit_out_; }

private:
    // The last ones, enough for what overlaps.
    template <size_t N> struct Last {
        std::array<double, N> at;
        size_t next = 0;
        void clear() { at.fill(-1.0e6); }
        void add(double t) { at[next++ % N] = t; }
    };
    // Follows something softly: its last two values.
    struct Soft {
        float was = 0.0f, now = 0.0f;
        void follow(float to, float share) {
            was = now;
            now += (to - now) * share;
        }
        float at(float u) const { return was + (now - was) * u; }
    };
    float between(double t) const;
    float slump(double t) const;
    float dance(double t) const;
    float ghost_gone(double t) const;
    double steps(double t) const;

    PacManWatcher watch_;
    Last<24> dots_;
    Last<4> hits_;
    double power_, dead_, won_, extra_, fruit_, back_;
    bool last_ = false, scared_ = false, fruit_out_ = false, away_ = false;
    Soft fear_, white_, chew_, swing_, look_x_, look_y_, slump_;
    double step_ = 0.0, step_was_ = 0.0; // the beat they all bounce on
    int score_ = 0, dots_eaten_ = 0, player_ = 0;
    int punches_ = 0, chews_ = 0, wins_ = 0, fruits_ = 0;
    uint64_t frame_ = 0;
    bool valid_ = false, played_ = false;
};

} // namespace ae
