// Galaxian's explosions (setting "animated explosions", with the smooth
// motion), drawn over the picture on the smooth motion's grid in place of the
// game's own (sprites 1C-1F, tiles C0-FF of the ship's columns: Placement's
// hide flags): an alien bursts into its own pixels, with a flash of its
// colour, a shock wave and embers, a flagship harder than the others; the
// player's ship lights up what is around it, throws two shock waves, burning pieces
// and a shower of embers. Same look as Moon Cresta's (mooncrst_fx.h).
// Everything comes from the object RAM and the tiles; the game itself is
// untouched.
#pragma once

#include "galaxian.h"
#include "spill.h"

#include <array>
#include <cstdint>
#include <vector>

namespace ae {

class GalaxianFx {
public:
    static constexpr double kShipFrames = 30.0; // the ship's fireball
    static constexpr double kRingFrames = 22.0; // a flagship's flash and shock wave

    void reset();
    // After every frame of the game.
    void update(const Galaxian& g);
    // The game's own explosions are to be hidden: update() has followed the
    // game up to this frame (not while it goes backwards).
    bool live(const Galaxian& g) const { return seen_ > 0 && frame_ == g.frame_count(); }

    // Adds the explosions at time t (in frames, as frame_count()) to `out`,
    // the picture k times larger.
    void draw(double t, int k, std::vector<uint32_t>& out) const;
    // What of them leaves the picture, as MoonCrestaFx::spill (light only).
    bool spill(double t, int k, std::vector<uint32_t>& out, SpillBox& box) const;

    size_t sparks() const { return sparks_.size(); }
    // Seen blowing up (for the tests): aliens still in the swarm, diving
    // ones, those of the two that were flagships, the ship; and the aliens
    // whose picture was not found.
    int swarm_hit() const { return swarm_hit_; }
    int divers_hit() const { return divers_hit_; }
    int flagships_hit() const { return flagships_hit_; }
    int ships_lost() const { return ships_lost_; }
    int unknown() const { return unknown_; }

private:
    struct Dot { // a pixel of what blows up, upright
        float x, y;
        uint32_t colour;
    };
    struct Spark {
        float x, y, vx, vy; // start (picture pixels), pixels per frame at the start
        uint32_t colour;    // 0: an ember, cooling from white to dark red
        double born;
        float life;
        float fall = 0.0f; // pixels a frame², downward
    };
    struct Blast { // an alien: flash and shock wave
        float x, y;
        double born;
        float scale; // 1: a flagship
        float r, g, b;
    };
    struct Burst { // the ship: the main fireball (scale 1), smaller ones after it
        float x, y;
        double born;
        float scale;
    };
    struct Chunk { // a burning piece of the ship
        float x, y, vx, vy;
        double born;
        float life;
    };
    struct Past { // a frame gone by
        std::array<uint8_t, 0x100> obj{};
        std::array<uint8_t, 0x400> cells{};
    };
    // Aliens hit in the swarm go from the tiles 3 frames before their
    // explosion shows.
    static constexpr int kPast = 8;

    const Past& past(int back) const { return past_[size_t((frame_ + kPast - uint64_t(back)) % kPast)]; }
    static void tile_dots(const Galaxian& g, const Past& p, int col, int line, int w, int h, int scroll, std::vector<Dot>& out);
    bool swarm_dots(const Galaxian& g, int slot, std::vector<Dot>& out, bool& flagship) const;
    bool diver_dots(const Galaxian& g, int slot, std::vector<Dot>& out, bool& flagship) const;
    void burst_alien(const std::vector<Dot>& dots, float cx, float cy, bool flagship);
    void burst_ship(const std::vector<Dot>& dots, float cx, float cy);
    void draw_explosions(SpillCanvas& to, double t, float k) const;
    static double burst_life(float scale) { return kShipFrames * (0.45 + 0.55 * double(scale)); }
    static double blast_life(float scale) { return kRingFrames * (0.5 + 0.5 * double(scale)); }

    std::vector<Spark> sparks_;
    std::vector<Blast> blasts_;
    std::vector<Burst> bursts_;
    std::vector<Chunk> chunks_;
    std::array<Past, kPast> past_{}; // by frame number
    uint64_t frame_ = 0;
    int seen_ = 0; // frames in past_
    int swarm_hit_ = 0, divers_hit_ = 0, flagships_hit_ = 0, ships_lost_ = 0, unknown_ = 0;
};

} // namespace ae
