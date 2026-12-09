// Smooth motion for Pac-Man: the board moves its eight hardware sprites by
// whole pixels, once per frame (60.61 Hz). On a faster display (120, 144 Hz,
// timer pacing), each refresh shows the sprites between their places of the
// last two frames, on a grid k times finer. Shown one frame late, as Space
// Invaders' smooth motion: a sprite never goes beyond where the game has it.
// The maze, the dots and the texts are the game's own picture, untouched.
#pragma once

#include "pacman.h"

#include <cstdint>
#include <vector>

namespace ae {

class PacManMotion {
public:
    static constexpr int kFactor = 4;  // sub-steps per pixel
    static constexpr int kMaxStep = 8; // farther in one frame: a jump (tunnel, new level, another use of the slot)

    void reset() { frames_ = 0; }
    // After every emulated frame.
    void update(const PacMan& p);

    // Where each slot is drawn at display time t (in emulated frames, as
    // MotionSmoother: frame_count() is the latest frame, frame_count() - 1 + a
    // between the last two), native top-left corners in 1/k pixels.
    PacMan::Places places(double t, int k) const;
    // Whether slot i glides between the last two frames (false: shown where it is).
    bool gliding(int i) const { return frames_ >= 2 && from_[size_t(i)] >= 0; }

    // The picture, k times larger, upright (kScreenWidth * k wide).
    void compose(const PacMan& p, double t, int k, std::vector<uint32_t>& out);

    // The same with the pixel smoothing (Scale2x / Scale3x / Scale4x, `level`
    // 1-3 as scale.h): the picture smoothing_factor times larger. The maze is
    // smoothed as the board draws it; each sprite is smoothed on its own
    // (against the transparent background) and placed on the finer grid, so
    // that it can glide in steps of 1/factor pixel.
    void compose_smooth(const PacMan& p, double t, int level, std::vector<uint32_t>& out);

private:
    PacMan::Sprites prev_{}, cur_{};
    uint64_t frame_ = 0; // frame_count() of cur_
    int frames_ = 0;     // frames seen since reset() (up to 2)
    // For each slot of cur_, the slot of prev_ holding the same character, -1: no glide.
    std::array<int, 8> from_{};
    // The tiles, enlarged once per emulated frame.
    std::vector<uint32_t> tiles_;
    uint64_t tiles_frame_ = ~uint64_t(0);
    int tiles_k_ = 0;
    std::vector<uint32_t> maze_, maze_smooth_;
    uint64_t maze_frame_ = ~uint64_t(0);
    int maze_level_ = 0;
    std::vector<uint32_t> sprite_, sprite_smooth_;
};

} // namespace ae
