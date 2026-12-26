// Smooth motion for Gorf. The game has no sprites, only a bitmap: it copies a
// picture there by exclusive or, copies it again to rub it out, then draws it
// at its next place, by whole pixels and at each thing's own pace. Those
// copies (Gorf::blits()) tell what is on the screen and where it goes: each
// thing is taken off the bitmap and drawn back, by exclusive or again, at the
// mean of its places over its pace (paced_axis.h), on a finer grid. Standing
// still, the picture is exactly the game's.
//
// The formations are drawn otherwise: one alien at a time, by a single copy
// that turns its old picture into the new one, two pixels away. Each alien
// glides from one to the other until its next step.
#pragma once

#include "gorf.h"
#include "gorf_poses.h"
#include "paced_axis.h"

#include <algorithm>
#include <cstdint>
#include <optional>
#include <vector>

namespace ae {

class GorfMotion {
public:
    static constexpr int kFactor = 4;    // sub-steps per pixel, without the pixel smoothing
    static constexpr float kMaxLink = 14.0f; // pixels: farther, another thing of the same kind
    static constexpr int kMaxStep = 8;   // pixels in one frame: farther, a jump cut
    static int factor(int level);

    bool glide = true;         // off: everything at the game's own places
    bool poses = false;        // the in-between pictures (gorf_poses.h), with the gliding, without the pixel smoothing
    bool hide_blasts = false;  // the explosions are drawn by the effects (gorf_fx.h)

    void reset();
    // After every emulated frame.
    void update(const Gorf& g);
    // The picture, factor(level) times larger, upright, at display time t (in
    // emulated frames, between frame_count() - 1 and frame_count()). Level:
    // the pixel smoothing (scale.h), 0 for none.
    void compose(const Gorf& g, double t, int level, std::vector<uint32_t>& out);

    struct Drawing { // values 0-3, upright
        int left = 0, top = 0, w = 0, h = 0;
        std::vector<uint8_t> v;
        bool operator==(const Drawing&) const = default;
    };
    struct Thing {
        int id = 0;
        uint16_t source = 0;
        Gorf::Picture kind = Gorf::Picture::Other;
        Drawing now;
        PacedAxis x, y;     // twice its middle
        bool fresh = true;  // drawn for the first time in the last frame
        GorfPoses::Node drawn; // which drawing of the ROM
        GorfPoses::Track track;
        // The flagship: the way it faces, and its half turn.
        bool right = true;
        double turn_from = 0.0, turn_start = -1000.0;
        bool gone = false;  // rubbed out as the frame ended, about to be drawn again
    };
    const std::vector<Thing>& things() const { return things_; }
    struct Place {
        double x = 0.0, y = 0.0;
    };
    // The middle of a thing at time t, in pixels.
    Place place(const Thing& th, double t) const;
    // Where the sky begins at time t, in pixels, while it leaves the first
    // mission: at one speed all along, whatever the game's own steps.
    static constexpr double kSkySpeed = 3.5;            // pixels a frame, about the game's
    static constexpr double kQuickSkySpeed = 8.0 / 3.0; // with Gorf::quick, the game's own again: 8 pixels every 3 frames
    double sky_speed() const { return sky_speed_; }
    std::optional<double> sky_edge(double t) const;
    // The flagship's angle at time t: 0 facing right, pi left.
    static double angle(const Thing& th, double t);
    // Pixels the CPU turns over one by one (Gorf::dots()): each one is swept
    // along its way instead, the force field fades.
    struct Sweep {
        Gorf::Dot dot;
        uint8_t to = 0;                   // the value there, once done
        double start = 0.0, length = 1.0; // frames
        double done(double t) const { return std::clamp((t - start) / length, 0.0, 1.0); }
    };
    const std::vector<Sweep>& sweeps() const { return sweeps_; }
    int posed() const { return posed_; } // in-between pictures in the last composition, for the tests
    int aliens() const { return int(aliens_.size()); } // followed in the formations, for the tests

private:
    struct Alien {
        Drawing now;
        double from_x = 0.0, from_y = 0.0; // where it glides from, against its place now
        uint64_t stepped = 0;
        double length = 0.0; // of the glide, in frames
        uint16_t drawing = 0; // of the ROM, when it is known
    };
    // Frames: a laser goes on by twelve pixels every three or four, a ray of the
    // Space Warp by one every two or so; the force field comes and goes at once.
    static constexpr double kBeamStep = 3.4, kRayStep = 2.2, kFieldFade = 6.0;
    static constexpr double kFirstStep = 24.0, kLongestStep = 40.0, kDropFrames = 10.0;

    void cut(const Gorf& g, const Gorf::Blit& b, Drawing& d) const;
    void step(const Drawing& change);
    void sweep(const Gorf& g);
    void pose(Thing& th, bool known);
    Place offset(const Alien& a, double t) const;
    uint8_t& under(int x, int y) { return under_[size_t(y) * Gorf::kScreenWidth + size_t(x)]; }
    uint8_t under(int x, int y) const { return under_[size_t(y) * Gorf::kScreenWidth + size_t(x)]; }

    std::vector<Thing> things_, lost_; // on the bitmap; rubbed out in this frame
    std::vector<Alien> aliens_;
    std::vector<Sweep> sweeps_;
    struct Beam {
        int x = 0;
        float way = 0.0f;
        double end = 0.0;
    };
    // The things go by the game's clock. On the frames it stands still
    // (Gorf::clock_moved()), a few in a hundred, they would all stop dead:
    // they are shown a little behind it instead, by a clock that never stops.
    static constexpr double kBehind = 0.5;           // ticks, on average
    static constexpr double kCatchUp = 0.04;         // of what it is off, in a frame
    static constexpr double kRateFrames = 64.0;      // the rate's memory
    static constexpr int kLongestWait = 3;           // frames; longer, the game itself has stopped
    void run_clock(bool waits, bool moved);
    double age(double t) const; // how far behind the last tick the things are shown, at time t
    double behind_ = 0.0, was_behind_ = 0.0; // as this frame ends, and as it began
    double rate_ = 1.0;
    int waited_ = 0;
    bool tick_ = true; // the things' places go on by one

    std::vector<Beam> beams_; // the lasers' heads and tails under way
    std::vector<uint8_t> under_; // the bitmap without the things, upright
    uint64_t frame_ = 0;
    bool valid_ = false;
    double sky_speed_ = kSkySpeed;
    std::optional<double> sky_start_; // the frame the sky began to fall
    int next_id_ = 1;
    GorfPoses poses_;
    int posed_ = 0;

    // What does not move, enlarged, once per emulated frame.
    std::vector<uint8_t> still_, fine_;
    std::vector<uint32_t> small_, back_, patch_, big_;
    uint64_t back_frame_ = ~uint64_t(0);
    int back_level_ = -1;
    bool back_glide_ = false;
};

} // namespace ae
