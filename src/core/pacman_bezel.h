// Pac-Man's 21:9 bezel, alive: still as its drawing, but when something that
// matters happens in the game, and then only those it is about move. An
// energizer: the ring's white line goes blue and the blue ghost trembles, white
// when the game's are. A ghost eaten: the boxer strikes, and only the eyes of the
// bezel's ghost are left, which fly away; it comes back from under the ring. A
// fruit eaten: the cherries jump. A life lost: all of them slump. A maze done or
// an extra life: the four Pac-Men of the corners dance.
// Dots, the player's moves and the time that goes by move nothing (Franck's wish).
// A function of time but for the events: a pause holds it still.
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
    int wins() const { return wins_; }
    int fruits() const { return fruits_; }
    bool scared() const { return scared_; }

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

    PacManWatcher watch_;
    Last<4> hits_;
    double dead_, won_, extra_, fruit_, back_;
    bool last_ = false, scared_ = false, fruit_out_ = false, away_ = false;
    Soft fear_, white_, slump_;
    int score_ = 0, dots_eaten_ = 0, player_ = 0;
    int punches_ = 0, wins_ = 0, fruits_ = 0;
    uint64_t frame_ = 0;
    bool valid_ = false, played_ = false;
};

} // namespace ae
