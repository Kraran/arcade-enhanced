// Smooth motion for Galaxian: the board moves everything by whole pixels,
// once per frame (60.61 Hz): the swarm and the player's ship (the scroll of
// their tile columns), the diving aliens (sprites) and the shots. On a faster
// display (120, 144 Hz, timer pacing), each refresh shows them between their
// places of the last two frames, on a grid k times finer. Shown one frame
// late, as the other games' smooth motion: nothing goes beyond where the game
// has it. The stars and the pictures of the tiles and sprites are the game's own.
// A sprite that moves every other frame (Moon Cresta's aliens) glides over
// both frames, half its step each, also on a 60 Hz display: shown up to one
// frame late, never beyond where the game has it.
#pragma once

#include "galaxian.h"

#include <array>
#include <cstdint>
#include <vector>

namespace ae {

class GalaxianMotion {
public:
    static constexpr int kFactor = 4;       // sub-steps per pixel without the pixel smoothing
    static constexpr int kMaxScrollStep = 8; // farther in one frame: a jump (a new ship, a new wave)
    static constexpr int kMaxSpriteStep = 8;
    static constexpr int kMaxShotStep = 8;

    void reset() { frames_ = 0; }
    // After every emulated frame.
    void update(const Galaxian& g);

    // Where things are drawn at display time t (in emulated frames, as the
    // other games: frame_count() is the latest frame, frame_count() - 1 + a
    // between the last two).
    Galaxian::Placement placement(double t) const;

    // The picture at time t, upright, k times larger: k = kFactor, or with
    // the pixel smoothing (`level` 1-3) its factor, each layer smoothed.
    void compose(const Galaxian& g, double t, int level, std::vector<uint32_t>& out, bool hide_flame = false);

    // Factor of the picture compose() makes.
    static int factor(int level);

private:
    // A sprite moving every other frame (Moon Cresta's aliens, 3-5 pixels
    // at a time): bit 0 this frame, bit 1 the last one... (1: it moved).
    static bool alternating_now(unsigned h) { return (h & 0xF) == 0x5; }  // moved now, not before, moved, not
    static bool alternating_last(unsigned h) { return (h & 0xF) == 0xA; } // still now, moved before, still, moved
    std::array<uint8_t, 0x100> prev2_{}, prev_{}, cur_{};
    std::array<unsigned, 8> moved_{}; // each sprite's last moves
    uint64_t frame_ = 0; // frame_count() of cur_
    int frames_ = 0;     // frames seen since reset() (up to 3)
};

} // namespace ae
