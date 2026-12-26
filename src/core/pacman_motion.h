// Smooth motion for Pac-Man: the board moves its eight hardware sprites by
// whole pixels, once per frame (60.61 Hz). On a faster display (120, 144 Hz,
// timer pacing), each refresh shows the sprites between their places of the
// last two frames, on a grid k times finer. Shown one frame late, as Space
// Invaders' smooth motion: a sprite never goes beyond where the game has it.
// The maze, the dots and the texts are the game's own picture, untouched.
#pragma once

#include "pacman.h"
#include "pacman_poses.h"

#include <array>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace ae {

class PacManMotion {
public:
    static constexpr int kFactor = 4;  // sub-steps per pixel
    static constexpr int kMaxStep = 8; // farther in one frame: a jump (tunnel, new level, another use of the slot)

    void reset() {
        frames_ = 0;
        morph_.active = false;
        pac_code_ = -1;
        dying_step_ = false;
        poses_.reset();
        // The cached tiles: a loaded state can have the same frame count.
        tiles_frame_ = maze_frame_ = ~uint64_t(0);
    }
    // After every emulated frame.
    void update(const PacMan& p);

    // Where each slot is drawn at display time t (in emulated frames, as
    // MotionSmoother: frame_count() is the latest frame, frame_count() - 1 + a
    // between the last two), native top-left corners in 1/k pixels.
    PacMan::Places places(double t, int k) const;
    // Whether slot i glides between the last two frames (false: shown where it is).
    bool gliding(int i) const { return frames_ >= 2 && from_[size_t(i)] >= 0; }

    // In-between poses of Pac-Man's death (the pictures 34-3F the game shows
    // for about 15 frames each): when the game shows the next picture, every
    // lit pixel of the old one travels to a pixel of the new one, as Space
    // Invaders' poses, over the time the last picture was shown. Pixels stay
    // on the game's grid; the colour is the new picture's.
    // Whether a pose is being morphed at display time t.
    bool posing(double t) const { return morph_.active && t < morph_.m0 + morph_.dur; }
    // The in-between pose at time t into `out` (upright 16 x 16, `clear`
    // transparent): the slot it replaces, or -1.
    int pose(double t, uint32_t* out, uint32_t clear);

    // The picture, k times larger, upright (kScreenWidth * k wide). `poses`:
    // with the in-between poses (off: the pictures the game shows): those of
    // PacManPoses, or with k = 1 the death's alone, on the game's grid.
    void compose(const PacMan& p, double t, int k, std::vector<uint32_t>& out, bool poses = false);

    // The same with the pixel smoothing (Scale2x / Scale3x / Scale4x, `level`
    // 1-3 as scale.h): the picture smoothing_factor times larger. The maze is
    // smoothed as the board draws it; each sprite is smoothed on its own
    // (against the transparent background) and placed on the finer grid, so
    // that it can glide in steps of 1/factor pixel.
    void compose_smooth(const PacMan& p, double t, int level, std::vector<uint32_t>& out, bool poses = false);

    static constexpr uint32_t kClear = 0x01000000u; // the board's colours never use the top byte
    PacManPoses& in_betweens() { return poses_; }

private:
    PacManPoses poses_;
    struct Morph {
        bool active = false;
        int slot = 0;                    // Pac-Man's slot in the latest frame
        std::array<uint32_t, 256> from{}, to{};
        double m0 = 0, dur = 1;
    } morph_;
    // Pac-Man's last picture (upright), its code, and when it last changed.
    std::array<uint32_t, 256> pac_img_{};
    int pac_code_ = -1;
    uint64_t pac_changed_ = 0;
    bool dying_step_ = false; // the last change was a step of the death
    struct Trip {
        int8_t fx, fy, tx, ty;
    };
    std::map<std::string, std::vector<Trip>> trips_;
    void update_pose(const PacMan& p, uint64_t f);
    const std::vector<Trip>& trips(const std::array<uint32_t, 256>& from, const std::array<uint32_t, 256>& to);
    std::array<uint32_t, 256> pose_img_{};

    PacMan::Sprites prev_{}, cur_{};
    uint64_t frame_ = 0; // frame_count() of cur_
    int frames_ = 0;     // frames seen since reset() (up to 2)
    // For each slot of cur_, the slot of prev_ holding the same character, -1: no glide.
    std::array<int, 8> from_{};
    // The tiles, enlarged once per emulated frame.
    std::vector<uint32_t> tiles_;
    uint64_t tiles_frame_ = ~uint64_t(0);
    int tiles_k_ = 0;
    int tiles_lang_ = -1; // text language the cached tiles were drawn in
    std::vector<uint32_t> maze_, maze_smooth_;
    uint64_t maze_frame_ = ~uint64_t(0);
    int maze_level_ = 0;
    int maze_lang_ = -1;
    std::vector<uint32_t> sprite_, sprite_smooth_;
};

} // namespace ae
