// Rain over Frogger's realistic scene (frogger_scene.h). Once at most on a
// board, and not on every one: the first frog home draws the lot, and the
// shower comes some time after it. It lasts a share of the time the board
// should take, at the player's pace. Clouds come first; the drops splash on the
// road and on what moves, make rings on the river, and leave puddles
// that dry afterwards.
// The lot depends on the game alone, so a replay has the same rain; so does
// all that is drawn, on each player's own time of play: a pause stops it and
// a rewind brings it back.
#pragma once

#include "frogger.h"

#include <array>
#include <cstdint>
#include <vector>

namespace ae {

class FroggerRain {
public:
    static constexpr float kChance = 0.4f; // of a shower, on a board
    static constexpr float kShare = 0.25f; // of the board's time: how long it lasts
    static constexpr float kShortest = 300.0f; // frames
    static constexpr float kRise = 150.0f, kClouds = 150.0f, kDrying = 720.0f; // frames: it comes and goes, the clouds before, the puddles after

    // After every emulated frame.
    void update(const Frogger& s);
    float rain() const;   // 0 none, 1 the shower at its strongest
    float clouds() const; // how much they take of the light, 0 to 1
    float wet() const;    // the road, 0 dry to 1
    bool any() const { return clouds() > 0.0f || wet() > 0.0f; }

    // How long the board should take, its first frogs home after so many frames.
    static float board_time(float so_far, int homes) { return so_far * float(Frogger::kBays) / (float(homes) + 0.5f); }
    static bool falls(uint32_t lot); // the draw itself

    void prepare(int k) const; // some hundredths of a second, the first time
    // What the rain does to the ground and to what moves on it, before the night darkens them (their marks stay).
    void draw_ground(double t, int k, std::vector<uint32_t>& out) const;
    // The drops in the air, over it all. `light`: the lamps', on these lines (see FroggerNight::darken()).
    void draw_drops(double t, int k, float dark, const std::vector<uint8_t>& light, int lit_from, int lit_end, std::vector<uint32_t>& out) const;

private:
    struct Sky { // a player's; in frames they have played
        double clock = 0.0;
        double since = 0.0; // the board's first
        int board = 0, homes = 0;
        bool known = false;             // since when they are on this board
        bool drawn = false;             // the lot, at `drawn_at`
        double drawn_at = 0.0;
        bool comes = false, came = false;
        double from = 0.0, to = 0.0;
    };
    static constexpr int kDrops = 1150;
    static constexpr float kPeriod = 60.0f, kLands = 26.0f; // frames: of a drop, from one to the next; it falls, then splashes
    struct Drop {
        float x, y, age, strong, size; // where it lands, in pixels; frames since then (below 0: it still falls)
    };
    bool drop(int i, double t, Drop& d) const;

    std::array<Sky, 2> skies_{};
    int player_ = 0;
    uint64_t frame_ = 0;
    bool valid_ = false;
    mutable std::vector<uint8_t> hollows_; // of the road, where the puddles are
    mutable int k_ = 0;
};

} // namespace ae
