// Smooth motion for Donkey Kong. The game moves its 16 x 16 sprites by whole
// pixels, each at its own pace: a rolling barrel every frame, Mario two frames
// out of three, Kong and the fireballs every other frame, the lifts every
// fourth. Each sprite is shown at the mean of its places over its pace's
// length: it then glides at a constant speed, on a grid finer than the
// game's pixels, a frame and a half late at most. That also smooths the
// motion on a display locked at 60 Hz; a faster display gets the places in
// between. The girders, the ladders and the texts are the game's own picture.
#pragma once

#include "dkong.h"
#include "dkong_belts.h"
#include "dkong_kong.h"
#include "dkong_mario.h"
#include "dkong_things.h"

#include <array>
#include <cstdint>
#include <vector>

namespace ae {

class DonkeyKongMotion {
public:
    static constexpr int kFactor = 4;   // sub-steps per pixel, without the pixel smoothing
    static constexpr int kMaxStep = 7;  // farther in one frame: another thing, or a jump cut
    static constexpr int kMaxPose = 3;  // farther with a new picture: Kong's arms, not a motion
    static constexpr int kMaxPace = 8;  // frames
    static int factor(int level);

    bool glide = true;        // off: the sprites at the game's own places
    bool roll = true;         // the barrels turn as they roll
    bool poses = true;        // the in-between pictures (dkong_mario.h, dkong_kong.h, dkong_things.h), the belts (dkong_belts.h), without the pixel smoothing
    bool hide_heart = false;  // the game's heart left out: drawn elsewhere
    bool hide_impact = false; // the ring of a smash is drawn by the effects (dkong_fx.h)

    void reset() {
        frames_ = 0;
        mario_.reset();
        kong_.restart();
        things_.restart();
    }
    const DonkeyKongKong& kong() const { return kong_; }
    const DonkeyKongThings& things() const { return things_; }
    const DonkeyKongBelts& belts() const { return belts_; }
    const DonkeyKongMario& mario() const { return mario_; }
    // After every emulated frame.
    void update(const DonkeyKong& dk);

    struct Place {
        double x = 0.0, y = 0.0; // upright top left corner, in pixels
    };
    // Where slot i is drawn at display time t (in emulated frames, between
    // frame_count() - 1 and frame_count()).
    Place place(int i, double t) const;
    // The frames its mean is made on, across and down.
    double pace_x(int i) const { return slots_[size_t(i)].x.pace; }
    double pace_y(int i) const { return slots_[size_t(i)].y.pace; }

    // The picture, factor(level) times larger, upright. Level: the pixel
    // smoothing (scale.h), 0 for none; each sprite is smoothed on its own.
    void compose(DonkeyKong& dk, double t, int level, std::vector<uint32_t>& out);

    // A barrel rolling, seen from its end (15; 19 the skull barrel) or from its
    // side, down a ladder (16-17, 1A-1B): the game shows a quarter turn, or
    // swaps its planks, every 4 or 5 frames. Drawn here turned by the way it
    // has gone, without slipping: into `out`, 16k x 16k. False: not a barrel.
    static bool rolling(const DonkeyKong& dk, const uint8_t* s, Place at, int k, std::vector<uint32_t>& out);

private:
    static constexpr int kPast = 2 * kMaxPace + 2;
    static constexpr double kPaceChange = 0.25; // a frame: the pace changes without a jolt
    static constexpr uint32_t kClear = 0x01000000u; // the board's colours never use the top byte

    struct Axis {
        std::array<int, size_t(kPast)> at{}; // the last places, newest first
        double pace = 1.0;
        void start(int v);
        void move(int d, bool glide);
        double mean(double age) const;
        int target() const; // the pace of the last steps, 0: unknown
    };
    struct Slot {
        Axis x, y;
    };
    std::array<Slot, size_t(DonkeyKong::kSlots)> slots_{};
    DonkeyKong::SpriteList list_{};
    DonkeyKongMario mario_;
    DonkeyKongKong kong_;
    DonkeyKongThings things_;
    DonkeyKongBelts belts_;
    uint64_t frame_ = 0;
    int frames_ = 0; // seen since reset() (up to 2)

    // The tiles enlarged, once per emulated frame.
    std::vector<uint32_t> tiles_, back_;
    uint64_t back_frame_ = ~uint64_t(0);
    int back_level_ = -1, back_language_ = -1;
    std::vector<uint32_t> small_, big_;
};

} // namespace ae
