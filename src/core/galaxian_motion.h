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
//
// In-between poses (`turning`; Galaxian's others: galaxian_poses.h): an alien turns by steps of 15
// degrees (7 pictures for a quarter turn and their flips), a new picture
// every 2 to 13 frames; and comes closer by growing pictures.
// The new picture is drawn turned back toward the old one (or at the old
// one's size), then brought to its own over the time the last step took:
// both ends are the game's own pictures. The game sometimes jumps up to half
// a turn in one picture (a U-turn): shown turning at kTurnRate at most, and
// a step coming while the last is still shown carries on from where it is.
#pragma once

#include "galaxian.h"
#include "galaxian_poses.h"
#include "spill.h"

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

    static constexpr int kMaxPoseFrames = 8; // a slower step is shown over this many frames
    static constexpr double kTurnRate = 3.14159265358979323846 / 9.0; // radians a frame, at most: half a turn in 9 frames

    void reset() {
        frames_ = 0;
        poses_ = {};
        pictures_.reset();
        drawn_ok_ = false;
    }
    // After every emulated frame.
    void update(const Galaxian& g);

    // Where things are drawn at display time t (in emulated frames, as the
    // other games: frame_count() is the latest frame, frame_count() - 1 + a
    // between the last two).
    Galaxian::Placement placement(double t) const;

    // The picture at time t, upright, k times larger: k = kFactor, or with
    // the pixel smoothing (`level` 1-3) its factor, each layer smoothed.
    void compose(const Galaxian& g, double t, int level, std::vector<uint32_t>& out, bool hide_flame = false,
                 bool hide_rocket_boom = false, bool hide_enemy_boom = false);

    // What of Galaxian's explosions (an alien's, the ship's) the picture just
    // composed leaves out, with the in-between poses: as MoonCrestaFx::spill
    // (their dots hide what is under them).
    bool spill(const Galaxian& g, std::vector<uint32_t>& out, SpillBox& box);

    // Factor of the picture compose() makes.
    static int factor(int level);

    // The aliens turning smoothly, Moon Cresta's coming closer, Galaxian's
    // swarm beating its wings and its explosions (setting "in-between
    // poses", with the smooth motion).
    bool turning = false;
    // Pose changes seen as turns and as zooms (for tests).
    int turns_seen() const { return turns_seen_; }
    int zooms_seen() const { return zooms_seen_; }
    int big_turns_seen() const { return big_turns_seen_; } // more than two steps at once (U-turns)

    // The heading of a turning alien's picture (shown code, flips: bit 0
    // x, bit 1 y), radians in the native picture, and its step; false for
    // other pictures. `moon`: Moon Cresta's pictures, else Galaxian's.
    static bool heading(int shown, int flips, double& angle, double& step, bool moon = true);
    const GalaxianPoses& pictures() const { return pictures_; }

private:
    // A sprite moving every other frame (Moon Cresta's aliens, 3-5 pixels
    // at a time): bit 0 this frame, bit 1 the last one... (1: it moved).
    static bool alternating_now(unsigned h) { return (h & 0xF) == 0x5; }  // moved now, not before, moved, not
    static bool alternating_last(unsigned h) { return (h & 0xF) == 0xA; } // still now, moved before, still, moved
    struct Pose {
        uint64_t frame = 0;   // the frame the new picture came (0: none)
        double period = 1.0;  // frames the step is shown over
        double turn = 0.0;    // the new picture turned by this looks like the old one
        double scale = 1.0;   // the old picture's size for the new one's
        double cx0 = 8, cy0 = 8, cx1 = 8, cy1 = 8; // middles of the old and new pictures
    };
    std::array<Pose, 8> poses_{};
    GalaxianPoses pictures_;
    Galaxian::Placement drawn_; // of the last picture composed, for spill()
    bool drawn_ok_ = false;
    std::array<int, 8> shown_{}, flips_{};
    std::array<uint64_t, 8> changed_{}; // the frame each sprite's picture last changed
    int turns_seen_ = 0, zooms_seen_ = 0, big_turns_seen_ = 0;
    void apply_poses(double t, Galaxian::Placement& p) const;
    std::array<uint8_t, 0x100> prev2_{}, prev_{}, cur_{};
    std::array<unsigned, 8> moved_{}; // each sprite's last moves
    uint64_t frame_ = 0; // frame_count() of cur_
    int frames_ = 0;     // frames seen since reset() (up to 3)
};

} // namespace ae
