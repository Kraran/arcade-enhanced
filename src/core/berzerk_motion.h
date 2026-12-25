// Smooth motion for Berzerk, on BerzerkFx's finer grid. The game moves
// everybody by one pixel at a time: the player every other frame, a robot
// every 6 to 12 frames (the more robots, the slower), Evil Otto in between.
// Each one is taken out of the picture and drawn again on its way from its
// last place to the new one, over a bit more than the time its steps take:
// up to a step and a half behind the game, never beyond it. The shots move at every frame: on a
// display that is not in step with the game, they are shown between their
// places of the last two frames.
//
// The game redraws a thing up to a step after it changed its record, so the
// place is checked against the picture: a thing not found there exactly is
// left as the game drew it.
#pragma once

#include "berzerk.h"

#include <array>
#include <cstdint>
#include <vector>

namespace ae {

class BerzerkMotion {
public:
    static constexpr int kW = Berzerk::kScreenWidth, kH = Berzerk::kScreenHeight;
    static constexpr int kMaxStep = 3;        // farther at once: another room, a record used again
    static constexpr double kLongestStep = 16.0; // frames; a longer wait was a rest
    // The cabinet's processor is often late with a step. A glide takes a bit
    // longer than the steps do on average, so that the next one is there before
    // it ends: nobody stops on the way, and the game keeps its speed.
    static constexpr double kPaceWeight = 0.15, kSpare = 1.0, kSpareShare = 1.25;

    void reset();
    // After each frame of the game, with its picture (render_rgb()).
    void update(const Berzerk& b, const std::vector<uint32_t>& picture);

    // A thing taken out of the picture: its pixels, and how far from the
    // game's place they are drawn (game pixels).
    struct Pixel {
        uint8_t x, y;
        uint32_t rgb;
    };
    struct Shown {
        std::vector<Pixel> pixels;
        float dx = 0.0f, dy = 0.0f;
    };
    // At time t (in frames, as frame_count()): takes the things out of the
    // picture of the last frame that are not drawn just where the game has them.
    std::vector<Shown> lift(double t, std::vector<uint32_t>& picture) const;
    // How far record i is drawn from the game's place; false if not followed.
    bool offset(int i, double t, float& dx, float& dy) const;
    // The same for a shot (slot of Berzerk::kShots).
    void shot_offset(int s, double t, float& dx, float& dy) const;
    // The place (left, top) the game's picture has record i at; false if not followed.
    bool drawn(int i, int& x, int& y) const;

private:
    struct Place {
        int x = 0, y = 0;
        uint16_t picture = 0; // address in the ROM: width in bytes, rows, then the rows
        bool operator==(const Place&) const = default;
    };
    struct Glide {
        double start = 0.0, frames = 1.0;
        double x0 = 0, y0 = 0, x1 = 0, y1 = 0;
        double x(double t) const;
        double y(double t) const;
    };
    struct Thing {
        bool known = false; // found in the picture at `at`
        Place at;
        Place last; // the record's last other content
        Place record;
        bool has_last = false, has_record = false;
        Glide now, before;    // the step being shown, and the one before it
        double stepped = 0.0; // the last step's frame
        double pace = 0.0;    // frames between the last steps (0: not known yet)
        bool resting = true;
    };
    struct Shot {
        bool on = false;
        int x = 0, y = 0, tail_x = 0, tail_y = 0;
        int dx = 0, dy = 0; // the last frame's move
    };
    static bool found(const Berzerk& b, const Place& p, const std::vector<uint32_t>& picture);
    std::array<Thing, Berzerk::kObjectCount> things_{};
    std::array<std::vector<Pixel>, Berzerk::kObjectCount> pixels_; // lit, this frame
    std::array<Shot, Berzerk::kShotCount> shots_{};
    uint64_t frame_ = 0;
    bool valid_ = false;
};

} // namespace ae
