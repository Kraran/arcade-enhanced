// Smooth motion for Spiders. The game has no sprites, only a bitmap: it copies
// a picture there by exclusive or, copies it again to rub it out, then draws
// it at its next place, by whole pixels, every frame or every second or fourth
// one. Those copies (Spiders::copies()) tell what is on the screen and where
// it goes: each thing is taken off the bitmap and drawn back, by exclusive or
// again, at the mean of its places over its pace (paced_axis.h), on a finer
// grid. Standing still, the picture is exactly the game's.
#pragma once

#include "paced_axis.h"
#include "spiders.h"

#include <cstdint>
#include <vector>

namespace ae {

class SpidersMotion {
public:
    static constexpr int kFactor = 4; // sub-steps per pixel, without the pixel smoothing
    static int factor(int level);

    bool glide = true;        // off: everything at the game's own places
    bool hide_blasts = false; // the explosions are drawn by the effects (spiders_fx.h)

    void reset();
    // After every emulated frame.
    void update(const Spiders& s);
    // The picture, factor(level) times larger, at display time t (in emulated
    // frames, between frame_count() - 1 and frame_count()). Level: the pixel
    // smoothing (scale.h), 0 for none.
    void compose(const Spiders& s, double t, int level, std::vector<uint32_t>& out);

    struct Drawing { // colours 0-7, upright, cut to what is lit
        int left = 0, top = 0, w = 0, h = 0;
        std::vector<uint8_t> v;
        bool operator==(const Drawing&) const = default;
    };
    struct Thing {
        Spiders::Thing kind = Spiders::Thing::Ship;
        uint16_t owner = 0;
        Drawing now;
        PacedAxis x, y;    // twice its place
        int at_x = 0, at_y = 0; // the same, the last one
        int nudge = 0;          // pixels down, to where the game means it to be
        uint64_t born = 0, drawn = 0; // frames
        bool fresh = true; // appeared in the last frame
        bool gone = false; // rubbed out as the frame ended, about to be drawn again
        bool late = false; // gone too: the frame ended just before it was drawn
    };
    const std::vector<Thing>& things() const { return things_; }
    struct Place {
        double x = 0.0, y = 0.0;
    };
    // The middle of its picture at time t, in pixels.
    Place place(const Thing& th, double t) const;
    // The bitmap without the things, for the tests.
    const std::vector<uint8_t>& under() const { return under_; }

private:
    static constexpr int kMaxStep = 9;       // pixels at once: farther, a jump cut
    static constexpr uint64_t kSettled = 12; // frames: a hatchling that has not moved has reached its place

    // The things go by the game's main loop. On the frames it misses
    // (Spiders::went_round()) they would all stop dead: they are shown a
    // little behind it instead, by a clock that never stops (as Gorf's).
    static constexpr double kBehind = 0.5;      // turns, on average
    static constexpr double kCatchUp = 0.04;    // of what it is off, in a frame
    static constexpr double kRateFrames = 64.0; // the rate's memory
    static constexpr int kLongestWait = 3;      // frames; longer, the game itself has stopped
    void run_clock(bool moved);
    double behind_ = 0.0, was_behind_ = 0.0; // as this frame ends, and as it began
    double rate_ = 1.0;
    int waited_ = 0;
    bool tick_ = true; // the things' places go on by one

    void toggle(const Drawing& d);

    std::vector<Thing> things_, lost_; // on the bitmap; rubbed out in this frame
    std::vector<uint8_t> under_;
    uint64_t frame_ = 0;
    bool valid_ = false;

    // What does not move, enlarged, once per emulated frame.
    std::vector<uint32_t> small_, back_, patch_, big_;
    std::vector<uint8_t> fine_;
    uint64_t back_frame_ = ~uint64_t(0);
    int back_level_ = -1;
};

} // namespace ae
