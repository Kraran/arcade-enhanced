// Smooth motion for Galaga: the board moves its sprites (the fighter, the
// enemies in formation and diving, the shots) by whole pixels once per frame
// (60.61 Hz), and the stars along their lines. On a display that is not in
// step with it (timer pacing, 75, 120, 144 Hz), each refresh shows them
// between their places of the last two frames, on a grid k times finer.
// Shown one frame late, as the other games' smooth motion: nothing goes
// beyond where the game has it. Tiles and pictures are the game's own.
#pragma once

#include "galaga.h"

#include <array>
#include <cstdint>
#include <vector>

namespace ae {

class GalagaMotion {
public:
    static constexpr int kFactor = 4;    // sub-steps per pixel
    static constexpr int kMaxStep = 8;   // farther in one frame: a jump (a new sprite, a reused entry)

    void reset() { frames_ = 0; }
    // After every emulated frame.
    void update(const Galaga& g);

    // Where the sprites are drawn at display time t (in emulated frames:
    // frame_count() is the latest frame, frame_count() - 1 + a between the
    // last two), and how far the stars are drawn back along their lines.
    Galaga::Placement placement(double t, double* star_shift = nullptr) const;

    // The picture at time t, upright, kFactor times larger.
    void compose(const Galaga& g, double t, std::vector<uint32_t>& out) const;

private:
    struct Snapshot {
        Galaga::Placement places;
        std::array<uint8_t, 64> colour{}; // the same sprite keeps its colour
        int star_step = 0;
    };
    Snapshot prev_, cur_;
    uint64_t frame_ = 0; // frame_count() of cur_
    int frames_ = 0;     // frames seen since reset() (up to 2)
};

} // namespace ae
